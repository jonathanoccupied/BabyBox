#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <string.h>
#include "bsp/nand_flash.h"
#include "esp_littlefs.h"
#include "nand_mount.h"
#define ESP_LITTLEFS_RAW_API
#include "lfs.h"

enum { PAGE = 2048, PAGES = 58595, DISK = PAGE * PAGES };
struct spi_nand_flash_device_t { int id; };
static spi_nand_flash_device_t flash;
static const char *scenario;
static esp_blockdev_handle_t current;
static esp_blockdev_handle_t probe;
static int initializations, releases, registrations, unmounts, reads, writes, syncs;
static bool ready, fail_io, checked_ro, checked_rw, raw_active;
static size_t used_bytes = 8 * PAGE;
static uint8_t buffer[2 * PAGE];
enum { IMAGE_PAGES = 3072, CLIP_BYTES = 4 * 1024 * 1024, CHUNK = 16384 };
static uint8_t (*image)[PAGE];
static int cache_attempts;

static bool is(const char *name) { return strcmp(name, scenario) == 0; }

size_t heap_caps_get_free_size(unsigned caps)
{
    assert(checked_ro && checked_rw && caps == (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    return (is("low_psram") ? 4 : 8) * 1024 * 1024;
}

void *heap_caps_malloc(size_t bytes, unsigned caps)
{
    assert(checked_ro && checked_rw && !ready && !cache_attempts++);
    assert(caps == (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) && bytes <= 512 * 1024);
    return is("no_psram") ? NULL : malloc(bytes);
}

void *heap_caps_malloc_prefer(size_t bytes, size_t num, ...)
{
    assert(num == 2);
    return is("alloc_failure") ? NULL : malloc(bytes);
}

// A single LittleFS v2 metadata commit, encoded in memory only. Vary the
// revision and CRC so the real parser must choose a valid superblock pair.
static void metadata(uint8_t *dst, unsigned page)
{
    const uint32_t name = (LFS_TYPE_SUPERBLOCK << 20) | 8;
    const uint32_t body = (LFS_TYPE_INLINESTRUCT << 20) | sizeof(lfs_superblock_t);
    const uint32_t crc = (LFS_TYPE_CCRC << 20) | (0x3ff << 10) | 4;
    const bool zero = is("zero_on_disk") || (is("zero_newer") && page == 1);
    const uint32_t count = zero ? 0 : is("one_block") ? 1 : PAGES;
    const uint32_t words[] = {
        lfs_tole32(1 + page), lfs_tobe32(name ^ UINT32_MAX), 0, 0,
        lfs_tobe32(body ^ name), lfs_tole32(LFS_DISK_VERSION),
        lfs_tole32(is("wrong_block_size") ? 4096 : PAGE),
        lfs_tole32(is("bad_newer_crc") ? count + page :
                   page == 0 && !is("zero_newer") ? count + 1 : count),
        lfs_tole32(LFS_NAME_MAX), lfs_tole32(LFS_FILE_MAX), lfs_tole32(LFS_ATTR_MAX),
        lfs_tobe32(crc ^ body),
    };
    memset(dst, 0xff, PAGE);
    memcpy(dst, words, sizeof words);
    memcpy(dst + 8, "littlefs", 8);
    uint32_t checksum = lfs_tole32(lfs_crc(UINT32_MAX, dst, sizeof words));
    if (is("bad_crc") || (is("bad_newer_crc") && page == 1)) checksum ^= 1;
    memcpy(dst + sizeof words, &checksum, sizeof checksum);
}

int test_lfs_mount(lfs_t *fs, const struct lfs_config *cfg)
{
    assert(!current && !raw_active && !ready && !registrations);
    assert(cfg->block_count >= 2 && cfg->block_count <= 59006);
    assert(cfg->block_size == PAGE && cfg->cache_size == PAGE);
    assert(cfg->read_size == PAGE && cfg->prog_size == PAGE);
    int before = reads;
    assert(cfg->read(cfg, UINT32_MAX, 0, buffer, PAGE) < 0);
    assert(cfg->read(cfg, 0, 1, buffer, PAGE) < 0);
    assert(cfg->read(cfg, 0, 0, buffer, PAGE - 1) < 0);
    assert(before == reads && cfg->prog(cfg, 0, 0, buffer, PAGE) < 0);
    assert(cfg->erase(cfg, 0) < 0 && cfg->sync(cfg) == 0 && !syncs && !writes);
    int result = lfs_mount(fs, cfg);
    raw_active = result == 0;
    return result;
}

int test_lfs_fs_stat(lfs_t *fs, struct lfs_fsinfo *info)
{
    assert(raw_active && !current);
    int result = lfs_fs_stat(fs, info);
    if (is("zero_reported")) info->block_count = 0;
    return is("stat_error") ? LFS_ERR_IO : result;
}

int test_lfs_unmount(lfs_t *fs)
{
    assert(raw_active && !current);
    int result = lfs_unmount(fs);
    raw_active = false;
    return is("unmount_error") ? LFS_ERR_IO : result;
}

spi_nand_flash_device_t *bsp_nand_flash_get_handle(void)
{
    return is("owned") || (initializations > releases && !is("init_error")) ? &flash : NULL;
}

esp_err_t bsp_nand_flash_init(const bsp_nand_flash_config_t *cfg, spi_nand_flash_device_t **out)
{
    // Zbit 0x5e is supported by the pinned vendor database, but absent from
    // the BSP's QIO bootstrap list. NULL would silently select QIO again.
    const bsp_nand_flash_config_t standard = BSP_NAND_FLASH_DEFAULT_CONFIG();
    assert(cfg && cfg->io_mode == SPI_NAND_IO_MODE_SIO);
    assert(cfg->flags == SPI_DEVICE_HALFDUPLEX && cfg->gc_factor == standard.gc_factor);
    assert(cfg->clock_speed_hz == standard.clock_speed_hz && cfg->queue_size == standard.queue_size);
    assert(cfg->max_transfer_sz == standard.max_transfer_sz);
    assert(out && !bsp_nand_flash_get_handle());
    initializations++;
    if (is("init_error")) return ESP_FAIL;
    *out = &flash;
    return ESP_OK;
}

esp_err_t bsp_nand_flash_deinit(void)
{
    assert(!current && bsp_nand_flash_get_handle() == &flash);
    releases++;
    return ESP_OK;
}

esp_err_t spi_nand_flash_get_page_size(spi_nand_flash_device_t *h, uint32_t *size)
{
    assert(h == &flash);
    *size = is("wrong_page") ? 4096 : PAGE;
    return is("size_error") ? ESP_FAIL : ESP_OK;
}

esp_err_t spi_nand_flash_get_page_count(spi_nand_flash_device_t *h, uint32_t *count)
{
    assert(h == &flash);
    *count = is("empty") ? 0 : is("huge") ? UINT32_MAX : PAGES;
    if (is("larger_capacity") || is("bad_newer_crc")) *count = 59006;
    if (is("smaller_capacity")) *count = PAGES - 1;
    return is("count_error") ? ESP_FAIL : ESP_OK;
}

esp_err_t spi_nand_flash_read_page(spi_nand_flash_device_t *h, uint8_t *dst, uint32_t page)
{
    assert(h == &flash && dst && page < PAGES);
    if (ready) assert(!nand_shutdown_hold()); // In-progress read cannot race a flush.
    reads++;
    if (image) {
        assert(page < IMAGE_PAGES);
        memcpy(dst, image[page], PAGE);
    } else if (page < 2) metadata(dst, page);
    else memset(dst, page & 0xff, PAGE);
    return is("read_error") || fail_io ? ESP_FAIL : ESP_OK;
}

esp_err_t spi_nand_flash_write_page(spi_nand_flash_device_t *h, const uint8_t *src, uint32_t page)
{
    assert(ready && h == &flash && src && page == PAGES - 1);
    writes++;
    return fail_io ? ESP_FAIL : ESP_OK;
}

esp_err_t spi_nand_flash_sync(spi_nand_flash_device_t *h)
{
    assert(ready && h == &flash);
    syncs++;
    return fail_io ? ESP_FAIL : ESP_OK;
}

int test_mount_stat(const char *path, struct stat *info)
{
    info->st_mode = S_IFDIR;
    errno = ENOENT;
    if (!strcmp(path, "/nand")) return is("occupied") || current ? 0 : -1;
    assert(current);
    const bool ideas = !strcmp(path, "/nand/ideas");
    assert(ideas || !strcmp(path, "/nand/system-update"));
    const bool ro = current->device_flags.read_only;
    if (is("regular_file")) info->st_mode = S_IFREG;
    if (is("unknown") || (!ro && (is("changed") || is("rw_unreg_error")))) return -1;
    if (ideas == is("update")) return -1;
    if (ro) checked_ro = true;
    else checked_rw = true;
    return 0;
}

static void assert_locked(esp_blockdev_handle_t dev)
{
    const esp_blockdev_ops_t *ops = dev->ops;
    assert(!ops->write || ops->write(dev, buffer, 0, PAGE) != ESP_OK);
    assert(!ops->erase || ops->erase(dev, 0, PAGE) != ESP_OK);
    if (ops->sync) (void)ops->sync(dev);
    assert(!syncs && !writes);
}

esp_err_t esp_vfs_littlefs_register(const esp_vfs_littlefs_conf_t *conf)
{
    esp_blockdev_handle_t dev = conf->blockdev;
    assert(!raw_active && !current && !strcmp(conf->base_path, "/nand"));
    assert(!conf->partition && !conf->partition_label && !conf->dont_mount);
    assert(!conf->grow_on_mount && !conf->format_if_mount_failed);
    assert(dev && dev->device_flags.read_only == conf->read_only);
    assert(!dev->device_flags.erase_before_write && !dev->device_flags.and_type_write);
    assert(!dev->device_flags.encrypted && dev->geometry.disk_size == DISK);
    assert(dev->geometry.read_size == PAGE && dev->geometry.write_size == PAGE);
    assert(!dev->geometry.recommended_read_size && !dev->geometry.recommended_write_size);
    assert(dev->ops && dev->ops->read && !dev->ops->release);
    assert_locked(dev);
    registrations++;
    if (conf->read_only) {
        assert(registrations == 1);
        probe = dev;
        if (is("ro_error")) return ESP_FAIL;
    } else {
        assert(registrations == 2 && checked_ro && unmounts == 1 && probe != dev);
        assert(!memcmp(&probe->geometry, &dev->geometry, sizeof(dev->geometry)));
        assert(dev->ops->write && dev->ops->erase && dev->ops->sync);
        if (is("rw_error")) return ESP_FAIL;
    }
    const int before = reads;
    if (dev->ops->read(dev, buffer, PAGE, 0, PAGE) != ESP_OK) return ESP_FAIL;
    if (dev->ops->read(dev, buffer, PAGE, 0, PAGE) != ESP_OK) return ESP_FAIL;
    assert(reads == before + 2 && !cache_attempts);
    current = dev;
    return ESP_OK;
}

esp_err_t esp_vfs_littlefs_unregister_blockdev(esp_blockdev_handle_t dev)
{
    assert(current && current == dev && !ready);
    assert_locked(dev);
    unmounts++;
    if (is("unregister_error") || (is("rw_unreg_error") && current != probe)) return ESP_FAIL;
    current = NULL;
    return ESP_OK;
}

esp_err_t esp_littlefs_blockdev_info(esp_blockdev_handle_t dev, size_t *total, size_t *used)
{
    assert(dev && dev == current && total);
    *total = is("wrong_total") ? DISK - PAGE : DISK;
    if (used) *used = is("full") ? DISK : is("bad_used") ? DISK + PAGE : used_bytes;
    return is("info_error") || fail_io ? ESP_FAIL : ESP_OK;
}

static void test_blockdev(void)
{
    esp_blockdev_handle_t dev = current;
    const esp_blockdev_ops_t *ops = dev->ops;
    assert_locked(probe);
    const int before = reads;
    assert(ops->read(dev, NULL, PAGE, 0, PAGE) != ESP_OK);
    assert(ops->read(dev, buffer, PAGE - 1, 0, PAGE) != ESP_OK);
    assert(ops->read(dev, buffer, PAGE, 1, PAGE) != ESP_OK);
    assert(ops->read(dev, buffer, PAGE, 0, PAGE - 1) != ESP_OK);
    assert(ops->read(dev, buffer, PAGE, DISK, PAGE) != ESP_OK);
    assert(ops->read(dev, buffer, PAGE, UINT64_MAX - PAGE + 1, PAGE) != ESP_OK);
    assert(reads == before);
    assert(ops->read(dev, buffer, PAGE, DISK - PAGE, PAGE) == ESP_OK);
    assert(buffer[0] == ((PAGES - 1) & 255) && buffer[PAGE - 1] == buffer[0]);
    assert(ops->write(dev, NULL, 0, PAGE) != ESP_OK);
    assert(ops->write(dev, buffer, DISK, PAGE) != ESP_OK);
    assert(ops->write(dev, buffer, 0, 0) != ESP_OK);
    assert(ops->erase(dev, DISK, PAGE) != ESP_OK);
    assert(ops->erase(dev, 0, PAGE) == ESP_OK && !writes);
    assert(ops->write(dev, buffer, DISK - PAGE, PAGE) == ESP_OK);
    assert(ops->sync(dev) == ESP_OK && syncs == 1 && writes == 1);
    fail_io = true;
    assert(ops->write(dev, buffer, DISK - PAGE, PAGE) != ESP_OK);
    assert(ops->read(dev, buffer, PAGE, PAGE, PAGE) != ESP_OK);
    assert(ops->sync(dev) != ESP_OK);
    fail_io = false;
}

static void test_coherence(void)
{
    const esp_blockdev_ops_t *ops = current->ops;
    const uint32_t addr = DISK - PAGE;
    int before = reads;
    assert(ops->read(current, buffer, PAGE, addr, PAGE) == ESP_OK);
    memset(buffer, 0, PAGE);
    assert(ops->read(current, buffer, PAGE, addr, PAGE) == ESP_OK);
    assert(reads == before + 1 && buffer[PAGE-1] == ((PAGES-1) & 255));
    assert(ops->write(current, buffer, addr, PAGE) == ESP_OK);
    assert(ops->read(current, buffer, PAGE, addr, PAGE) == ESP_OK && reads == before + 2);
    fail_io = true;
    assert(ops->write(current, buffer, addr, PAGE) != ESP_OK);
    assert(ops->read(current, buffer, PAGE, addr, PAGE) != ESP_OK && reads == before + 3);
    fail_io = false;
    assert(ops->read(current, buffer, PAGE, addr, PAGE) == ESP_OK && reads == before + 4);
    assert(ops->erase(current, addr, PAGE) == ESP_OK);
    assert(ops->read(current, buffer, PAGE, addr, PAGE) == ESP_OK && reads == before + 5);
}

// Build a synthetic file in host RAM only. The pinned LittleFS implementation
// chooses the CTZ chain; the device adapter sees only its subsequent reads.
static int image_read(const struct lfs_config *cfg, lfs_block_t block, lfs_off_t off,
                      void *dst, lfs_size_t size)
{
    assert(block < IMAGE_PAGES && off == 0 && size == PAGE);
    if (cfg->context) {
        return current->ops->read(current, dst, size, block * PAGE, size) == ESP_OK ? 0 : LFS_ERR_IO;
    }
    memcpy(dst, image[block], PAGE);
    return 0;
}

static int image_prog(const struct lfs_config *cfg, lfs_block_t block, lfs_off_t off,
                      const void *src, lfs_size_t size)
{
    assert(!cfg->context && block < IMAGE_PAGES && off == 0 && size == PAGE);
    memcpy(image[block], src, size);
    return 0;
}

static int image_erase(const struct lfs_config *cfg, lfs_block_t block)
{
    assert(!cfg->context && block < IMAGE_PAGES);
    memset(image[block], 0xff, PAGE);
    return 0;
}

static int image_sync(const struct lfs_config *cfg) { (void)cfg; return 0; }

static void test_ctz(void)
{
    struct lfs_config cfg = {
        .read = image_read, .prog = image_prog, .erase = image_erase, .sync = image_sync,
        .read_size = PAGE, .prog_size = PAGE, .cache_size = PAGE, .block_size = PAGE,
        .block_count = IMAGE_PAGES, .block_cycles = 512, .lookahead_size = 128,
    };
    lfs_t fs;
    lfs_file_t file;
    uint32_t data[CHUNK / sizeof(uint32_t)];
    image = calloc(IMAGE_PAGES, PAGE);
    assert(image && lfs_format(&fs, &cfg) == 0 && lfs_mount(&fs, &cfg) == 0);
    assert(lfs_file_open(&fs, &file, "clip", LFS_O_CREAT | LFS_O_WRONLY) == 0);
    for (unsigned i = 0; i < CLIP_BYTES; i += CHUNK) {
        for (unsigned j = 0; j < CHUNK / sizeof(*data); ++j) data[j] = i + j;
        assert(lfs_file_write(&fs, &file, data, CHUNK) == CHUNK);
    }
    assert(lfs_file_close(&fs, &file) == 0 && lfs_unmount(&fs) == 0);
    cfg.context = current;
    assert(lfs_mount(&fs, &cfg) == 0 && lfs_file_open(&fs, &file, "clip", LFS_O_RDONLY) == 0);
    const int before = reads;
    for (unsigned i = 0; i < CLIP_BYTES; i += CHUNK) {
        assert(lfs_file_read(&fs, &file, data, CHUNK) == CHUNK);
        for (unsigned j = 0; j < CHUNK / sizeof(*data); ++j) assert(data[j] == i + j);
    }
    const int count = reads - before;
    fprintf(stderr, "%s 4 MiB LittleFS sequential read: %d device reads\n", scenario, count);
    assert(is("ctz") ? count < 2200 : count > 10000);
    assert(cache_attempts == !is("low_psram"));
    assert(lfs_file_close(&fs, &file) == 0 && lfs_unmount(&fs) == 0);
    free(image);
    image = NULL;
}

static void test_success(void)
{
    size_t total, free_bytes;
    assert(nand_mount_existing(&total, &free_bytes));
    assert(total == DISK && free_bytes == DISK - used_bytes && reads >= 2);
    assert(checked_ro && checked_rw && current && !current->device_flags.read_only);
    assert(!writes && !syncs);
    ready = true;
    used_bytes += PAGE;
    assert(nand_mount_existing(&total, &free_bytes) && free_bytes == DISK - used_bytes);
    fail_io = true;
    assert(!nand_mount_existing(&total, &free_bytes) && !total && !free_bytes);
    fail_io = false;
    assert(nand_mount_existing(&total, &free_bytes));
    assert(registrations == 2 && unmounts == 1 && !releases && initializations == 1);
    test_blockdev();
    if (is("ctz") || is("no_psram") || is("low_psram")) test_ctz();
    if (is("ctz")) test_coherence();
    int count = syncs;
    fail_io = true;
    assert(!nand_shutdown_hold() && syncs == count + 1);
    fail_io = false;
    assert(nand_shutdown_hold() && syncs == count + 2);
    assert(!nand_shutdown_hold());
    assert(current->ops->read(current, buffer, PAGE, 0, PAGE) != ESP_OK);
    assert(current->ops->write(current, buffer, DISK - PAGE, PAGE) != ESP_OK);
    assert(current->ops->sync(current) != ESP_OK);
    nand_shutdown_release();
    assert(current->ops->read(current, buffer, PAGE, 0, PAGE) == ESP_OK);
    assert(nand_shutdown_hold());
    nand_shutdown_release();
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    scenario = argv[1];
    size_t total = 1, free_bytes = 2;
    assert(!nand_mount_existing(NULL, &free_bytes) && !nand_mount_existing(&total, NULL));
    assert(!initializations);
    assert(nand_shutdown_hold() && !syncs);
    nand_shutdown_release();
    if (is("ideas") || is("update") || is("larger_capacity") || is("bad_newer_crc") ||
        is("ctz") || is("no_psram") || is("low_psram")) {
        test_success();
    } else {
        assert(!nand_mount_existing(&total, &free_bytes) && !total && !free_bytes);
        assert(!writes && !syncs);
        if (is("bad_crc") || is("wrong_block_size") || is("smaller_capacity") ||
            is("one_block") || is("alloc_failure") || is("read_error") ||
            is("zero_on_disk") || is("zero_newer") || is("zero_reported") || is("stat_error") || is("unmount_error")) assert(!registrations);
        if (is("owned") || is("occupied")) assert(!initializations && !releases);
        if (!is("rw_error") && !is("changed") && !is("rw_unreg_error")) assert(registrations < 2);
        if (is("unregister_error") || is("rw_unreg_error")) {
            assert(current && !releases);
            assert(!nand_mount_existing(&total, &free_bytes) && !releases && initializations == 1);
            assert_locked(current);
        } else {
            assert(!current && releases == initializations - is("init_error"));
        }
    }
    assert(!raw_active);
    printf("mount %s ok\n", scenario);
    return 0;
}
