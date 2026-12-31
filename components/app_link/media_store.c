// SPDX-License-Identifier: Apache-2.0
#include "media_store.h"
#ifdef ESP_PLATFORM
#include "app_media.h"
#endif
#include "nand_mount.h"
#include "link_internal.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#ifdef ESP_PLATFORM
#define MEDIA_STORE_ROOT "/nand/xiaote"
#define path_stat stat // LittleFS has no symbolic links.
#else
// The host harness supplies a path under its own temporary directory.
#define path_stat lstat
#endif
#define DIRECTORY MEDIA_STORE_ROOT "/"
#define SNAPSHOT DIRECTORY "catalog.bin"
#define SNAPSHOT_TMP DIRECTORY ".catalog.tmp"
#define VOICES DIRECTORY "voices.bin"
#define VOICES_TMP DIRECTORY ".voices.tmp"
#define LESSONS DIRECTORY "lessons.bin"
#define RESULTS DIRECTORY "results.bin"
#define PACKAGE_TMP DIRECTORY ".asset.tmp"

enum {
    NAME_LEN = 32, PATH_BYTES = sizeof(DIRECTORY) + NAME_LEN,
    IO_SIZE = 16 * 1024, INDEX_MAX = 240 * 1024, VOICES_MAX = 400 * 1024,
    LESSONS_MAX = 512 * 1024 + 32, RESULTS_MAX = 64 * 1024,
    PREVIEW_CHUNK = 4096, MAX_JPEG = 196608, FRAME_HEADER = 4,
    PCM_10_FPS = 3200, PCM_20_FPS = 1600,
    LIMIT = 48 * 1024 * 1024, RESERVE = 16 * 1024 * 1024,
    // Allow for filesystem allocation rounding and metadata even at the limit.
    MARGIN = 512 * 1024,
    // Each 2 KiB page can contain CTZ pointers. Even a 48 MiB file needs
    // fewer than 16 pointers per page. Include temp, rename and directory COW.
    PAGE_BYTES = 2048, PAYLOAD = PAGE_BYTES - 16 * sizeof(uint32_t),
    METADATA = 8 * PAGE_BYTES,
};

static struct {
    atomic_bool ready;
    SemaphoreHandle_t lock;
    char *buffers;
    size_t used;
    // Only the sync task owns this conservative estimate. No other task writes
    // to the volume. Never credit space for deletions before a fresh scan.
    struct {
        size_t limit, room;
        bool valid, changed;
    } quota;
    struct {
        FILE *fp;
        char path[PATH_BYTES];
        size_t previous, expected, remaining;
        bool failed;
    } writer;
    struct {
        FILE *fp;
        char path[PATH_BYTES];
        size_t remaining;
    } reader;
    // Only the path is shared. The low-priority preview worker owns its fd.
    char preview[PATH_BYTES];
} store;

// The mutex serializes pinning against unlink and rename. Ordinary reads and
// writes have different FILEs and buffers, serialized by LittleFS itself.
static void lock(void) { (void)xSemaphoreTake(store.lock, portMAX_DELAY); }
static void unlock(void) { (void)xSemaphoreGive(store.lock); }

// Under store.lock. Neither a replacement nor pruning may invalidate a
// published file while it is open, including the preview's open/close window.
static bool is_pinned(const char *path)
{
    return (store.reader.fp && !strcmp(store.reader.path, path)) || !strcmp(store.preview, path);
}

static void charge(size_t cost)
{
    store.quota.room = cost < store.quota.room ? store.quota.room - cost : 0;
    store.quota.changed = true;
}

static bool idle(void)
{
    // The first mount precedes publication of any NAND reader. Do not disable
    // the entire store for this boot if streaming just started during startup.
    if (!atomic_load(&store.ready)) return true;
    if (link_playing() || store.writer.fp) return false;
    lock();
    bool free_reader = !store.reader.fp;
    unlock();
    return free_reader;
}

// esp_littlefs_blockdev_info holds the volume lock through a full traversal.
// Only the initial mount or a low/invalid balance needs that work.
static bool refresh_space(void)
{
    if (!idle()) return false;
    store.quota.valid = false;
    size_t total, available;
    if (!nand_mount_existing(&total, &available) || !total || available > total) return false;
    store.quota.limit = total / 2 < LIMIT ? total / 2 : LIMIT;
    const size_t minimum = total / 4 > RESERVE ? total / 4 : RESERVE;
    store.quota.room = available > minimum + MARGIN ? available - minimum - MARGIN : 0;
#ifdef ESP_PLATFORM
    // Never let cache fills consume the space reserved for family recordings.
    const size_t messages = store.quota.room / 2;
    store.quota.room -= messages;
    app_media_message_set_budget(messages);
#endif
    store.quota.valid = true;
    store.quota.changed = false;
    return true;
}

static size_t writable_bytes(void)
{
    if (!store.quota.valid || store.quota.room <= METADATA) return 0;
    return ((store.quota.room - METADATA) / PAGE_BYTES) * PAYLOAD;
}

static bool reserve_file(size_t bytes)
{
    if (!bytes || bytes > LIMIT || bytes > writable_bytes()) return false;
    charge(METADATA + (1 + (bytes - 1) / PAYLOAD) * PAGE_BYTES);
    return true;
}

static bool asset_path(char *path, const char *asset)
{
    if (!asset || strlen(asset) != NAME_LEN || strspn(asset, "0123456789abcdef") != NAME_LEN)
        return false;
    memcpy(path, DIRECTORY, sizeof(DIRECTORY) - 1);
    memcpy(path + sizeof(DIRECTORY) - 1, asset, NAME_LEN + 1);
    return true;
}

static bool file_size(const char *path, size_t *bytes)
{
    struct stat st;
    if (path_stat(path, &st) || !S_ISREG(st.st_mode) || st.st_size < 0 ||
        (uint64_t)st.st_size > SIZE_MAX) return false;
    *bytes = (size_t)st.st_size;
    return true;
}

static bool absent(const char *path)
{
    struct stat st;
    return path_stat(path, &st) != 0 && errno == ENOENT;
}

static bool discard(const char *path)
{
    size_t bytes;
    if (absent(path)) return true;
    if (!file_size(path, &bytes) || unlink(path) != 0) {
        store.quota.valid = false;
        return false;
    }
    charge(METADATA);
    return true;
}

typedef bool (*keep_fn)(const char *, size_t, void *);

static bool scan(keep_fn keep, void *context)
{
    DIR *dir = opendir(MEDIA_STORE_ROOT);
    if (!dir) {
        store.used = SIZE_MAX;
        return false;
    }
    size_t used = 0;
    bool valid = true;
    for (;;) {
        errno = 0;
        struct dirent *entry = readdir(dir);
        if (!entry) {
            valid = errno == 0;
            break;
        }
        char path[PATH_BYTES];
        if (!asset_path(path, entry->d_name)) continue;
        struct stat st;
        if (path_stat(path, &st) != 0 || st.st_size < 0 || (uint64_t)st.st_size > SIZE_MAX - used) {
            valid = false;
            break;
        }
        if (!S_ISREG(st.st_mode)) continue;
        size_t size = (size_t)st.st_size;
        if (keep && !keep(entry->d_name, size, context)) {
            lock();
            bool pinned = is_pinned(path);
            bool removed = !pinned && unlink(path) == 0;
            unlock();
            if (removed) {
                charge(METADATA);
                continue;
            }
            if (!pinned) store.quota.valid = false;
        }
        used += size;
    }
    if (closedir(dir) != 0) valid = false;
    // A failed scan cannot establish the quota. Retry at the next idle check.
    store.used = valid ? used : SIZE_MAX;
    return valid;
}

bool media_store_start(void)
{
    if (atomic_load(&store.ready)) return true;
    if (!refresh_space()) return false;
#ifdef ESP_PLATFORM
    // A broken or full cache directory must not hide independent recordings.
    app_media_message_mount();
#endif
    struct stat st;
    if (path_stat(MEDIA_STORE_ROOT, &st) != 0) {
        if (errno != ENOENT || store.quota.room < METADATA || mkdir(MEDIA_STORE_ROOT, 0700) != 0)
            return false;
        charge(METADATA);
    } else if (!S_ISDIR(st.st_mode)) return false;
    // A pending index might withdraw content. Never roll back to the old
    // index if power failed after staging a change but before its rename.
    if (!absent(SNAPSHOT_TMP) && (!discard(SNAPSHOT) || !discard(SNAPSHOT_TMP))) return false;
    // An unfinished voice or lesson checkpoint never replaces the committed one.
    // Its cleanup must not prevent access to the independent catalog.
    (void)discard(VOICES_TMP);
    (void)discard(LESSONS ".tmp");
    (void)discard(RESULTS ".tmp");
    if (!discard(PACKAGE_TMP) || !scan(NULL, NULL)) return false;
    store.lock = xSemaphoreCreateMutex();
    if (!store.lock) return false;
    store.buffers = heap_caps_malloc(2 * IO_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!store.buffers) {
        vSemaphoreDelete(store.lock);
        return false;
    }
    atomic_store(&store.ready, true);
    return true;
}

size_t media_store_budget(void)
{
    if (!atomic_load(&store.ready) || store.writer.fp) return 0;
    if (store.used == SIZE_MAX && (!idle() || !scan(NULL, NULL))) return 0;
    size_t needed = store.used < store.quota.limit ? store.quota.limit - store.used : 0;
    if (!store.quota.valid || store.quota.room <= MARGIN ||
        (store.quota.changed && writable_bytes() < needed)) {
        if (!refresh_space()) return 0;
    }
    size_t limit = store.quota.limit, room = writable_bytes();
    return store.used >= limit || room >= limit - store.used ? limit : store.used + room;
}

static FILE *buffered(const char *path, const char *mode, char *buf)
{
    FILE *fp = fopen(path, mode);
    if (fp && setvbuf(fp, buf, _IOFBF, IO_SIZE) != 0) {
        fclose(fp);
        return NULL;
    }
    return fp;
}

static bool finish_file(FILE *fp, bool commit)
{
    bool synced = !ferror(fp) && (!commit || (!fflush(fp) && !fsync(fileno(fp))));
    return fclose(fp) == 0 && synced;
}

// No backup index. Its names and IDs could refer to revoked media.
typedef struct { uint32_t magic, length, checksum; } header_t;
#define CATALOG_MAGIC UINT32_C(0x31434458)
#define VOICE_MAGIC UINT32_C(0x31564458)
// XDL1 may contain legacy speech. Ignore it until a refreshed deck is available.
// Pending answers have a separate snapshot and must survive voice upgrades.
#define LESSON_MAGIC UINT32_C(0x324C4458)
#define RESULT_MAGIC UINT32_C(0x31524458)

static uint32_t checksum(const char *data, size_t bytes)
{
    uint32_t h = UINT32_C(2166136261);
    for (size_t i = 0; i < bytes; ++i) h = (h ^ (uint8_t)data[i]) * UINT32_C(16777619);
    return h;
}

static int load_header(FILE *fp, size_t size, uint32_t magic, header_t *h)
{
    size_t limit = INDEX_MAX;
    if (magic == VOICE_MAGIC) limit = VOICES_MAX;
    if (magic == LESSON_MAGIC) limit = LESSONS_MAX;
    if (magic == RESULT_MAGIC) limit = RESULTS_MAX;
    if (size <= sizeof *h || size > sizeof *h + limit) return -1;
    // A short read despite a complete file size does not prove corruption.
    if (fread(h, 1, sizeof *h, fp) != sizeof *h) return -2;
    if (h->magic != magic || h->length != size - sizeof *h) return -1;
    return (int)h->length;
}

static bool read_payload(FILE *fp, const header_t *header, void *dst)
{
    if (header->magic != LESSON_MAGIC && header->magic != RESULT_MAGIC)
        return fread(dst, 1, header->length, fp) == header->length;
    // A new playback request may arrive halfway through a large offline deck.
    for (size_t pos = 0; pos < header->length; pos += IO_SIZE) {
        size_t n = header->length - pos;
        if (n > IO_SIZE) n = IO_SIZE;
        if (link_playing() || fread((uint8_t *)dst + pos, 1, n, fp) != n) return false;
    }
    return true;
}

static int load_snapshot(const char *path, uint32_t magic, void *dst, size_t capacity)
{
    if (!dst) return -1;
    if (!atomic_load(&store.ready) || store.writer.fp) return -2;
    struct stat st;
    if (path_stat(path, &st)) return errno == ENOENT ? -1 : -2;
    if (!S_ISREG(st.st_mode) || st.st_size < 0 || (uint64_t)st.st_size > SIZE_MAX) return -1;
    FILE *fp = buffered(path, "rb", store.buffers);
    if (!fp) return -2;
    header_t h;
    int n = load_header(fp, (size_t)st.st_size, magic, &h);
    if (n > 0) {
        if (h.length > capacity) n = -1;
        else if (!read_payload(fp, &h, dst)) n = -2;
        else if (checksum(dst, h.length) != h.checksum) n = -1;
    }
    return finish_file(fp, false) ? n : -2;
}

int media_store_load(char *json, size_t capacity)
{
    if (!atomic_load(&store.ready) || !absent(SNAPSHOT_TMP)) return -1;
    int n = load_snapshot(SNAPSHOT, CATALOG_MAGIC, json, capacity);
    if (n < 0 || memchr(json, 0, (size_t)n)) return -1;
    if ((size_t)n < capacity) json[n] = 0;
    return n;
}

int media_store_voice_load(void *dst, size_t capacity)
{
    return load_snapshot(VOICES, VOICE_MAGIC, dst, capacity);
}

int media_store_learning_load(bool deck, void *dst, size_t capacity)
{
    return deck ? load_snapshot(LESSONS, LESSON_MAGIC, dst, capacity)
                : load_snapshot(RESULTS, RESULT_MAGIC, dst, capacity);
}

static bool matches(const char *path, const char *data, const header_t *expected)
{
    size_t size;
    if (!file_size(path, &size)) return false;
    FILE *fp = buffered(path, "rb", store.buffers);
    if (!fp) return false;
    header_t h;
    bool same = load_header(fp, size, expected->magic, &h) > 0 && h.length == expected->length &&
                h.checksum == expected->checksum;
    char block[1024];
    for (size_t offset = 0; same && offset < h.length; offset += sizeof block) {
        size_t n = h.length - offset;
        if (n > sizeof block) n = sizeof block;
        same = (expected->magic == CATALOG_MAGIC || !link_playing()) &&
               fread(block, 1, n, fp) == n && !memcmp(data + offset, block, n);
    }
    return finish_file(fp, false) && same;
}

bool media_store_save(const char *json, size_t bytes)
{
    if (!atomic_load(&store.ready) || store.writer.fp || !json || !bytes || bytes > INDEX_MAX ||
        memchr(json, 0, bytes)) return false;
    const header_t h = {CATALOG_MAGIC, (uint32_t)bytes, checksum(json, bytes)};
    if (absent(SNAPSHOT_TMP) && matches(SNAPSHOT, json, &h)) return true;
    size_t cost = sizeof h + bytes;
    bool ready = discard(SNAPSHOT_TMP) && (cost <= writable_bytes() || refresh_space());
    FILE *fp = ready && reserve_file(cost) ? buffered(SNAPSHOT_TMP, "wb", store.buffers) : NULL;
    if (fp) {
        bool written = fwrite(&h, 1, sizeof h, fp) == sizeof h && fwrite(json, 1, bytes, fp) == bytes;
        size_t actual;
        if (finish_file(fp, written) && written && file_size(SNAPSHOT_TMP, &actual) &&
            actual == sizeof h + bytes && rename(SNAPSHOT_TMP, SNAPSHOT) == 0) return true;
    }
    // Fail closed. Keep the pending marker if the prior index cannot be removed.
    store.quota.valid = false;
    if (discard(SNAPSHOT)) (void)discard(SNAPSHOT_TMP);
    return false;
}

static bool save_checked_snapshot(const char *path, const char *stage, uint32_t magic,
                                  const void *src, size_t bytes, size_t limit)
{
    if (!atomic_load(&store.ready) || !src || !bytes || bytes > limit || !idle()) return false;
    const header_t h = {magic, (uint32_t)bytes, checksum(src, bytes)};
    if (matches(path, src, &h)) return true;
    const size_t cost = sizeof h + bytes;
    if (link_playing() || !discard(stage) ||
        (cost > writable_bytes() && !refresh_space()) || !reserve_file(cost)) return false;
    FILE *fp = buffered(stage, "wb", store.buffers);
    if (fp) {
        bool ok = fwrite(&h, 1, sizeof h, fp) == sizeof h;
        for (size_t offset = 0; ok && offset < bytes; offset += IO_SIZE) {
            size_t n = bytes - offset < IO_SIZE ? bytes - offset : IO_SIZE;
            ok = !link_playing() && fwrite((const char *)src + offset, 1, n, fp) == n;
        }
        ok = ok && !link_playing();
        if (finish_file(fp, ok) && ok && matches(stage, src, &h) &&
            !link_playing() && rename(stage, path) == 0) return true;
    }
    store.quota.valid = false;
    (void)discard(stage);
    return false;
}

bool media_store_voice_save(const void *src, size_t bytes)
{
    return save_checked_snapshot(VOICES, VOICES_TMP, VOICE_MAGIC, src, bytes, VOICES_MAX);
}

bool media_store_learning_save(bool deck, const void *src, size_t bytes)
{
    return deck ? save_checked_snapshot(LESSONS, LESSONS ".tmp", LESSON_MAGIC, src, bytes, LESSONS_MAX)
                : save_checked_snapshot(RESULTS, RESULTS ".tmp", RESULT_MAGIC, src, bytes, RESULTS_MAX);
}

void media_store_prune(keep_fn keep, void *context)
{
    if (atomic_load(&store.ready) && keep && !store.writer.fp) (void)scan(keep, context);
}

bool media_store_has(const char *asset, size_t bytes)
{
    char path[PATH_BYTES];
    size_t actual;
    return atomic_load(&store.ready) && bytes && bytes <= LIMIT && asset_path(path, asset) &&
           file_size(path, &actual) && actual == bytes;
}

static size_t read_preview(int fd, uint8_t *data, size_t available)
{
    if (link_playing() || read(fd, data, FRAME_HEADER) != FRAME_HEADER) return 0;
    const uint32_t word = data[0] | (uint32_t)data[1] << 8 |
                          (uint32_t)data[2] << 16 | (uint32_t)data[3] << 24;
    const size_t prefix = FRAME_HEADER + ((word >> 31) ? PCM_20_FPS : PCM_10_FPS);
    const size_t jpeg = word & UINT32_C(0x7fffffff);
    if (jpeg < 4 || jpeg > MAX_JPEG || prefix + jpeg > available) return 0;
    const size_t end = prefix + jpeg;
    for (size_t pos = FRAME_HEADER; pos < end;) {
        const size_t count = end - pos < PREVIEW_CHUNK ? end - pos : PREVIEW_CHUNK;
        if (link_playing() || read(fd, data + pos, count) != (ssize_t)count) return 0;
        pos += count;
    }
    if (data[prefix] != 0xff || data[prefix+1] != 0xd8 ||
        data[end-2] != 0xff || data[end-1] != 0xd9) return 0;
    return end;
}

bool media_store_preview(const char *asset, void *dst, size_t capacity, size_t *bytes)
{
    if (bytes) *bytes = 0;
    char path[PATH_BYTES];
    if (!atomic_load(&store.ready) || !bytes || !dst || capacity < FRAME_HEADER ||
        !asset_path(path, asset) || link_playing()) return false;
    lock();
    const bool pinned = !store.preview[0];
    if (pinned) memcpy(store.preview, path, sizeof path);
    unlock();
    if (!pinned) return false;

    // The player can open its own handle immediately. Avoid stdio read-ahead
    // past the first packet, and yield to playback at each chunk boundary.
    size_t size, copied = 0;
    if (!link_playing() && file_size(path, &size) && size >= FRAME_HEADER && size <= LIMIT) {
        int fd = open(path, O_RDONLY);
        if (fd >= 0) {
            copied = read_preview(fd, dst, size < capacity ? size : capacity);
            if (close(fd) != 0) copied = 0;
        }
    }
    lock();
    store.preview[0] = 0;
    unlock();
    if (link_playing() || !copied) return false;
    *bytes = copied;
    return true;
}

bool media_store_begin(const char *asset, size_t bytes)
{
    char path[PATH_BYTES];
    size_t limit = store.quota.limit;
    if (!atomic_load(&store.ready) || store.writer.fp || !bytes || !asset_path(path, asset) ||
        bytes > limit || bytes > writable_bytes()) return false;
    size_t previous = 0;
    if (!absent(path) && !file_size(path, &previous)) return false;
    if (store.used == SIZE_MAX || previous > store.used || store.used - previous > limit - bytes ||
        !discard(PACKAGE_TMP) || !reserve_file(bytes)) return false;
    FILE *fp = buffered(PACKAGE_TMP, "wb", store.buffers);
    if (!fp) {
        store.quota.valid = false;
        return false;
    }
    store.writer.fp = fp;
    memcpy(store.writer.path, path, sizeof path);
    store.writer.expected = bytes;
    store.writer.remaining = bytes;
    store.writer.previous = previous;
    store.writer.failed = false;
    return true;
}

bool media_store_write(const void *chunk, size_t length)
{
    if (!store.writer.fp || store.writer.failed) return false;
    if (!chunk || !length || length > store.writer.remaining ||
        fwrite(chunk, 1, length, store.writer.fp) != length) {
        store.writer.failed = true;
        return false;
    }
    store.writer.remaining -= length;
    return true;
}

bool media_store_finish(bool commit)
{
    if (!store.writer.fp) return false;
    bool valid = commit && !store.writer.failed && !store.writer.remaining;
    bool synced = finish_file(store.writer.fp, valid);
    store.writer.fp = NULL;
    size_t bytes;
    if (!synced || store.writer.failed) {
        store.quota.valid = false;
    } else if (valid && (!file_size(PACKAGE_TMP, &bytes) || bytes != store.writer.expected)) {
        store.quota.valid = false;
    } else if (valid) {
        lock();
        const char *path = store.writer.path;
        bool pinned = is_pinned(path);
        bool published = !pinned && rename(PACKAGE_TMP, path) == 0;
        unlock();
        if (published) {
            store.used = store.used - store.writer.previous + bytes;
            return true;
        }
        if (!pinned) store.quota.valid = false;
    }
    return discard(PACKAGE_TMP) && !commit && synced;
}

bool media_store_open(const char *asset, size_t size)
{
    char path[PATH_BYTES];
    if (!atomic_load(&store.ready) || !size || size > LIMIT || !asset_path(path, asset)) return false;
    lock();
    size_t actual;
    bool ok = !store.reader.fp && file_size(path, &actual) && actual == size;
    if (ok) {
        store.reader.fp = buffered(path, "rb", store.buffers + IO_SIZE);
        ok = store.reader.fp != NULL;
        memcpy(store.reader.path, path, sizeof path);
        store.reader.remaining = size;
    }
    unlock();
    return ok;
}

int media_store_read(void *dst, size_t bytes)
{
    if (!store.reader.fp || !dst || !bytes) return -1;
    if (!store.reader.remaining) return 0;
    if (bytes > store.reader.remaining) bytes = store.reader.remaining;
    size_t n = fread(dst, 1, bytes, store.reader.fp);
    if (n != bytes || ferror(store.reader.fp)) return -1;
    store.reader.remaining -= n;
    return (int)n;
}

void media_store_close(void)
{
    if (!atomic_load(&store.ready)) return;
    lock();
    if (store.reader.fp) {
        fclose(store.reader.fp);
        store.reader.fp = NULL;
    }
    unlock();
}
