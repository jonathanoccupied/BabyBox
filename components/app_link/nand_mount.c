#include "nand_mount.h"

#include <errno.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "bsp/nand_flash.h"
#include "esp_blockdev.h"
#include "esp_heap_caps.h"
#include "esp_littlefs.h"
#include "esp_log.h"
// Public shim loads the pinned component's lfs_config.h and sdkconfig ABI.
// Use this API exclusively before either VFS registration.
#define ESP_LITTLEFS_RAW_API
#include "lfs.h"

enum { LOGICAL_PAGE = 2048, CACHE_PAGES = 64, PSRAM_RESERVE = 4 * 1024 * 1024 };
static const char *const TAG = "nand_mount";
static const char *const ROOT = "/nand";

// Each sequential LittleFS block lookup visits the same CTZ skip-list pages.
// Keep those hot even across power-of-two strides that alias a direct map.
typedef struct {
    uint32_t page, touched;
} cache_tag_t;

typedef struct {
    uint32_t tick;
    cache_tag_t tags[CACHE_PAGES];
    uint8_t data[CACHE_PAGES][LOGICAL_PAGE];
} page_cache_t;

// The cache worker owns setup. No other task accesses /nand until it succeeds.
// The descriptors and cache live for the entire mount. LittleFS serializes
// all volume callbacks, including cache lookups, fills and invalidations.
typedef struct {
    spi_nand_flash_device_t *flash;
    page_cache_t *cache;
    esp_blockdev_t probe;
    esp_blockdev_t volume;
    bool attempted;
    bool read_error;
    bool writable;
} nand_state_t;

static nand_state_t state;

// LittleFS already serializes regular callbacks. The extra gate covers
// independent player/thumbnail reads racing an out-of-band shutdown flush.
static atomic_flag page_busy = ATOMIC_FLAG_INIT;

void nand_shutdown_release(void)
{
    atomic_flag_clear(&page_busy);
}

bool nand_shutdown_hold(void)
{
    if (atomic_flag_test_and_set(&page_busy)) return false;
    if (!state.writable || spi_nand_flash_sync(state.flash) == ESP_OK) return true;
    nand_shutdown_release();
    return false;
}

static page_cache_t *create_cache(void)
{
    const unsigned caps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    if (heap_caps_get_free_size(caps) < PSRAM_RESERVE + sizeof(page_cache_t)) return NULL;
    page_cache_t *cache = heap_caps_malloc(sizeof *cache, caps);
    if (cache) {
        cache->tick = 0;
        memset(cache->tags, 0xff, sizeof cache->tags);
    }
    return cache;
}

// UINT32_MAX cannot be a valid logical page. Prefer a free slot, otherwise
// use the least recently visited page. Unsigned age tolerates tick wrap.
static unsigned cache_slot(const page_cache_t *cache, uint32_t page)
{
    unsigned slot = 0;
    for (unsigned i = 0; i < CACHE_PAGES; ++i) {
        if (cache->tags[i].page == page) return i;
        if (cache->tags[i].page == UINT32_MAX ||
            (cache->tags[slot].page != UINT32_MAX &&
             cache->tick - cache->tags[i].touched > cache->tick - cache->tags[slot].touched)) {
            slot = i;
        }
    }
    return slot;
}

static void invalidate_page(page_cache_t *cache, uint32_t page)
{
    if (!cache) return;
    cache_tag_t *tag = &cache->tags[cache_slot(cache, page)];
    if (tag->page == page) tag->page = UINT32_MAX;
}

// The logical LittleFS block, program unit and read unit are each one Dhara
// page. LittleFS BDL callbacks never cross a block boundary.
static bool valid_page(esp_blockdev_handle_t dev, uint64_t addr, size_t len)
{
    return dev && dev->ctx && addr % LOGICAL_PAGE == 0 &&
           addr < dev->geometry.disk_size && len == LOGICAL_PAGE;
}

static esp_err_t page_read(esp_blockdev_handle_t dev, uint8_t *dst, size_t capacity,
                           uint64_t addr, size_t len)
{
    if (!dst || len > capacity || !valid_page(dev, addr, len)) return ESP_ERR_INVALID_ARG;
    nand_state_t *ctx = dev->ctx;
    const uint32_t page = (uint32_t)(addr / LOGICAL_PAGE);
    page_cache_t *cache = dev == &ctx->volume ? ctx->cache : NULL;
    const unsigned slot = cache ? cache_slot(cache, page) : 0;
    if (cache && cache->tags[slot].page == page) {
        cache->tags[slot].touched = ++cache->tick;
        memcpy(dst, cache->data[slot], LOGICAL_PAGE);
        return ESP_OK;
    }
    // Use the BSP's logical translation, including the driver's own ECC
    // maintenance. Never address, trim or erase a physical NAND block.
    if (atomic_flag_test_and_set(&page_busy)) return ESP_ERR_INVALID_STATE;
    esp_err_t result = spi_nand_flash_read_page(ctx->flash, dst, page);
    atomic_flag_clear(&page_busy);
    if (result == ESP_OK && cache) {
        memcpy(cache->data[slot], dst, LOGICAL_PAGE);
        cache->tags[slot] = (cache_tag_t){ .page = page, .touched = ++cache->tick };
    }
    if (result != ESP_OK && !ctx->writable) ctx->read_error = true;
    return result;
}

static bool can_write(esp_blockdev_handle_t dev)
{
    const nand_state_t *ctx = dev->ctx;
    return ctx->writable && dev == &ctx->volume && !dev->device_flags.read_only;
}

static esp_err_t page_write(esp_blockdev_handle_t dev, const uint8_t *src, uint64_t addr, size_t len)
{
    if (!src || !valid_page(dev, addr, len)) return ESP_ERR_INVALID_ARG;
    if (!can_write(dev)) return ESP_ERR_INVALID_STATE;
    const nand_state_t *ctx = dev->ctx;
    const uint32_t page = (uint32_t)(addr / LOGICAL_PAGE);
    // A failed program can leave the backing page in an uncertain state.
    invalidate_page(ctx->cache, page);
    if (atomic_flag_test_and_set(&page_busy)) return ESP_ERR_INVALID_STATE;
    esp_err_t result = spi_nand_flash_write_page(ctx->flash, src, page);
    atomic_flag_clear(&page_busy);
    return result;
}

static esp_err_t logical_erase(esp_blockdev_handle_t dev, uint64_t addr, size_t len)
{
    // Dhara supports full logical page replacement. No physical erase or
    // discard is necessary, even though LittleFS requires this callback.
    if (!valid_page(dev, addr, len)) return ESP_ERR_INVALID_ARG;
    if (!can_write(dev)) return ESP_ERR_INVALID_STATE;
    const nand_state_t *ctx = dev->ctx;
    invalidate_page(ctx->cache, (uint32_t)(addr / LOGICAL_PAGE));
    return ESP_OK;
}

static esp_err_t page_sync(esp_blockdev_handle_t dev)
{
    if (!dev || !dev->ctx) return ESP_ERR_INVALID_ARG;
    const nand_state_t *ctx = dev->ctx;
    if (!can_write(dev)) return ESP_OK;
    if (atomic_flag_test_and_set(&page_busy)) return ESP_ERR_INVALID_STATE;
    esp_err_t result = spi_nand_flash_sync(ctx->flash);
    atomic_flag_clear(&page_busy);
    return result;
}

static const esp_blockdev_ops_t page_ops = {
    .read = page_read,
    .write = page_write,
    .erase = logical_erase,
    .sync = page_sync,
};

// A volume retains its original size even if Dhara's bad-block estimate
// changes. Let LittleFS validate its own metadata pair and discover the size.
// The driver count is a strict upper bound throughout this read-only probe.
static int probe_read(const struct lfs_config *cfg, lfs_block_t block, lfs_off_t off,
                      void *dst, lfs_size_t size)
{
    const uint64_t addr = (uint64_t)block * LOGICAL_PAGE;
    if (off || size != LOGICAL_PAGE) return LFS_ERR_IO;
    return page_read(cfg->context, dst, size, addr, size) == ESP_OK ? 0 : LFS_ERR_IO;
}

static int reject_program(const struct lfs_config *cfg, lfs_block_t block, lfs_off_t off,
                          const void *src, lfs_size_t size)
{
    (void)cfg; (void)block; (void)off; (void)src; (void)size;
    return LFS_ERR_IO;
}

static int reject_erase(const struct lfs_config *cfg, lfs_block_t block)
{
    (void)cfg; (void)block;
    return LFS_ERR_IO;
}

static int probe_sync(const struct lfs_config *cfg)
{
    (void)cfg;
    return 0;
}

// In the pinned LittleFS, block_count=0 discovery can divide by zero
// *inside* lfs_mount for a malformed superblock, before lfs_fs_stat runs.
// Read a bounded hint from each root metadata page. A hint is untrusted:
// only LittleFS can validate the active commit, CRC and exact block count.
static uint32_t volume_hint(const uint8_t *page, uint32_t limit)
{
    for (size_t off = 0; off <= LOGICAL_PAGE - sizeof(lfs_superblock_t); off++) {
        lfs_superblock_t sb;
        memcpy(&sb, page + off, sizeof sb);
        uint32_t version = lfs_fromle32(sb.version);
        uint32_t count = lfs_fromle32(sb.block_count);
        if ((version >> 16) == LFS_DISK_VERSION_MAJOR && version <= LFS_DISK_VERSION &&
            lfs_fromle32(sb.block_size) == LOGICAL_PAGE && count >= 2 && count <= limit) {
            return count;
        }
    }
    return 0;
}

static int mount_probe(lfs_t *fs, struct lfs_config *cfg, uint32_t limit)
{
    uint32_t hints[2];
    for (unsigned i = 0; i < 2; i++) {
        if (probe_read(cfg, i, 0, cfg->read_buffer, LOGICAL_PAGE) != 0) return LFS_ERR_IO;
        hints[i] = volume_hint(cfg->read_buffer, limit);
    }
    // A stale or damaged copy can differ. Retry only a count mismatch,
    // never a read failure, and never pass a zero count to LittleFS.
    cfg->block_count = hints[1] ? hints[1] : hints[0];
    if (!cfg->block_count) return LFS_ERR_INVAL;
    int result = lfs_mount(fs, cfg);
    if (result == LFS_ERR_INVAL && hints[0] && hints[0] != cfg->block_count) {
        cfg->block_count = hints[0];
        result = lfs_mount(fs, cfg);
    }
    return result;
}

static bool discover_volume(nand_state_t *ctx, uint32_t limit)
{
    struct {
        lfs_t fs;
        struct lfs_config cfg;
        uint8_t page[LOGICAL_PAGE];
    } *probe = calloc(1, sizeof *probe);
    if (!probe) return false;
    probe->cfg = (struct lfs_config){
        .context = &ctx->probe,
        .read = probe_read, .prog = reject_program, .erase = reject_erase, .sync = probe_sync,
        .read_size = LOGICAL_PAGE, .prog_size = LOGICAL_PAGE, .cache_size = LOGICAL_PAGE,
        .block_size = LOGICAL_PAGE, .read_buffer = probe->page,
        .lookahead_size = CONFIG_LITTLEFS_LOOKAHEAD_SIZE,
        .block_cycles = CONFIG_LITTLEFS_BLOCK_CYCLES,
    };
    struct lfs_fsinfo info = {0};
    int result = mount_probe(&probe->fs, &probe->cfg, limit);
    if (result == 0) {
        result = lfs_fs_stat(&probe->fs, &info);
        if (lfs_unmount(&probe->fs) != 0) result = LFS_ERR_IO;
    }
    free(probe);
    if (result || ctx->read_error || info.block_size != LOGICAL_PAGE ||
        info.block_count < 2 || info.block_count > limit) {
        ESP_LOGW(TAG, "NAND geometry rejected, result=%d volume=%u limit=%u",
                 result, (unsigned)info.block_count, (unsigned)limit);
        return false;
    }
    ESP_LOGI(TAG, "NAND volume pages=%u driver limit=%u",
             (unsigned)info.block_count, (unsigned)limit);
    ctx->probe.geometry.disk_size = (uint64_t)LOGICAL_PAGE * info.block_count;
    return true;
}

static bool prepare_geometry(nand_state_t *ctx)
{
    uint32_t size = 0, count = 0;
    if (!ctx->flash || spi_nand_flash_get_page_size(ctx->flash, &size) != ESP_OK ||
        size != LOGICAL_PAGE || spi_nand_flash_get_page_count(ctx->flash, &count) != ESP_OK ||
        count < 2 || count > UINT32_MAX / LOGICAL_PAGE) {
        ESP_LOGW(TAG, "unrecognized NAND geometry");
        return false;
    }
    // Start with the access ceiling. Both VFS registrations below will
    // require the exact discovered volume size and never grow the filesystem.
    ctx->probe = (esp_blockdev_t){
        .ctx = ctx,
        .device_flags = { .read_only = true },
        .geometry = {
            .disk_size = (uint64_t)size * count,
            .read_size = size,
            .write_size = size,
            .erase_size = size,
        },
        .ops = &page_ops,
    };
    if (!discover_volume(ctx, count)) return false;
    ctx->volume = ctx->probe;
    ctx->volume.device_flags.read_only = false;
    return true;
}

static bool is_directory(const char *path)
{
    struct stat info;
    return stat(path, &info) == 0 && S_ISDIR(info.st_mode);
}

static bool recognized_volume(const nand_state_t *ctx)
{
    return (is_directory("/nand/ideas") || is_directory("/nand/system-update")) && !ctx->read_error;
}

static bool capacity(esp_blockdev_handle_t dev, size_t *total_bytes, size_t *free_bytes)
{
    size_t total = 0, used = 0;
    // This LittleFS port clamps traversal errors to "full". Treat that and
    // impossible usage as unavailable rather than authorizing any eviction.
    if (esp_littlefs_blockdev_info(dev, &total, &used) != ESP_OK ||
        total != dev->geometry.disk_size || used < 2 * LOGICAL_PAGE ||
        used >= total || used % LOGICAL_PAGE != 0) {
        return false;
    }
    *total_bytes = total;
    *free_bytes = total - used;
    return true;
}

static bool mount_volume(esp_blockdev_handle_t dev)
{
    const esp_vfs_littlefs_conf_t cfg = {
        .base_path = ROOT,
        .blockdev = dev,
        .read_only = dev->device_flags.read_only,
        .format_if_mount_failed = false,
        .grow_on_mount = false,
    };
    return esp_vfs_littlefs_register(&cfg) == ESP_OK;
}

static bool release_mount(esp_blockdev_handle_t dev)
{
    if (esp_vfs_littlefs_unregister_blockdev(dev) != ESP_OK) {
        // A surviving VFS reference must retain a live (write-locked) device.
        ESP_LOGE(TAG, "unregister failed, keeping NAND write-locked");
        return false;
    }
    return true;
}

static bool close_device(void)
{
    if (bsp_nand_flash_deinit() != ESP_OK) ESP_LOGW(TAG, "NAND shutdown failed");
    return false;
}

static bool open_existing(nand_state_t *ctx, size_t *total_bytes, size_t *free_bytes)
{
    struct stat info;
    if (bsp_nand_flash_get_handle() || stat(ROOT, &info) == 0 || errno != ENOENT) return false;
    // The BSP's QIO bootstrap list lacks Zbit (0x5e). In SIO the BSP holds
    // WP# and HOLD# high and the NAND driver checks both vendor and device ID.
    bsp_nand_flash_config_t cfg = BSP_NAND_FLASH_DEFAULT_CONFIG();
    cfg.io_mode = SPI_NAND_IO_MODE_SIO;
    if (bsp_nand_flash_init(&cfg, &ctx->flash) != ESP_OK) return false;
    if (!prepare_geometry(ctx) || !mount_volume(&ctx->probe)) return close_device();

    size_t total = 0, available = 0;
    const bool known = recognized_volume(ctx) &&
                       capacity(&ctx->probe, &total, &available) && !ctx->read_error;
    if (!release_mount(&ctx->probe)) return false;
    if (!known || !mount_volume(&ctx->volume)) return close_device();

    // The second mount still cannot program or sync until Vibe's identity
    // is confirmed again. Both mounts use the very same live Dhara session.
    if (!recognized_volume(ctx)) {
        if (!release_mount(&ctx->volume)) return false;
        return close_device();
    }
    // Keep all discovery, capacity and identity checks uncached.
    ctx->cache = create_cache();
    ctx->writable = true;
    ESP_LOGI(TAG, "NAND read cache pages=%u", ctx->cache ? (unsigned)CACHE_PAGES : 0u);
    *total_bytes = total;
    *free_bytes = available;
    ESP_LOGI(TAG, "existing Vibe volume mounted, total=%zu free=%zu", total, available);
    return true;
}

bool nand_mount_existing(size_t *total_bytes, size_t *free_bytes)
{
    if (total_bytes) *total_bytes = 0;
    if (free_bytes) *free_bytes = 0;
    if (!total_bytes || !free_bytes || total_bytes == free_bytes) return false;
    if (state.writable) return capacity(&state.volume, total_bytes, free_bytes);
    if (state.attempted) return false;
    state.attempted = true;
    if (open_existing(&state, total_bytes, free_bytes)) return true;
    ESP_LOGW(TAG, "existing Vibe volume not verified, cache disabled");
    return false;
}
