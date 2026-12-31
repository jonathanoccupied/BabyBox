// SPDX-License-Identifier: Apache-2.0
#include "message_archive.h"
#include "app_media.h"
#include "media_core.h"
#include "message_store.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifdef ESP_PLATFORM
#define MESSAGE_ARCHIVE_ROOT "/nand/xiaote-recordings"
#define path_stat stat // LittleFS has no symbolic links.
#else
#define path_stat lstat
#endif

enum {
    PATH_CAP = sizeof(MESSAGE_ARCHIVE_ROOT) + sizeof("/.00000000.tmp"),
    NAND_PAGE = 2048, PAYLOAD_BYTES = NAND_PAGE - 64,
    METADATA = 16 * NAND_PAGE,
    // One write can overlap the volume owner's free-space traversal.
    IN_FLIGHT = 384 * 1024
};

static atomic_size_t room;

void app_media_message_set_budget(size_t bytes)
{
    atomic_store(&room, bytes > IN_FLIGHT ? bytes - IN_FLIGHT : 0);
}

static size_t charge_for(size_t bytes)
{
    size_t pages = (sizeof(message_header_t) + bytes + PAYLOAD_BYTES - 1) / PAYLOAD_BYTES;
    return pages * NAND_PAGE + METADATA;
}

static bool reserve(size_t bytes)
{
    size_t balance = atomic_load(&room);
    while (balance >= bytes) {
        if (atomic_compare_exchange_weak(&room, &balance, balance - bytes)) return true;
    }
    return false;
}

static bool ensure_directory(void)
{
    struct stat st;
    if (!path_stat(MESSAGE_ARCHIVE_ROOT, &st)) return S_ISDIR(st.st_mode);
    return errno == ENOENT && !mkdir(MESSAGE_ARCHIVE_ROOT, 0700);
}

static int compare_ids(const void *left, const void *right)
{
    uint32_t a = *(const uint32_t *)left, b = *(const uint32_t *)right;
    return (a > b) - (a < b);
}

static bool index_name(message_archive_t *archive, const char *name)
{
    bool staged = *name == '.';
    if (staged) name++;
    if (strnlen(name, 13) != 12 || strspn(name, "0123456789abcdef") != 8 ||
        strcmp(name + 8, staged ? ".tmp" : ".ddm")) return true;
    uint32_t id = (uint32_t)strtoul(name, NULL, 16);
    // The high bit is reserved for the NAND identity namespace.
    if (!id || id > INT32_MAX) return true;
    // Keep the ordinal even if an individual committed file is damaged.
    // A later checksum failure must never shift another recording's ID.
    if (!staged) {
        if (archive->count == MESSAGE_LIMIT) return false;
        archive->ids[archive->count++] = id;
    }
    if (archive->next && id >= archive->next) archive->next = id + 1;
    return true;
}

bool message_archive_scan(message_archive_t *archive)
{
    archive->count = 0;
    archive->next = 1;
    struct stat st;
    if (path_stat(MESSAGE_ARCHIVE_ROOT, &st)) return errno == ENOENT;
    if (!S_ISDIR(st.st_mode)) return false;
    DIR *dir = opendir(MESSAGE_ARCHIVE_ROOT);
    if (!dir) return false;
    bool ok;
    do {
        errno = 0;
        struct dirent *entry = readdir(dir);
        if (!entry) {
            ok = !errno;
            break;
        }
        ok = index_name(archive, entry->d_name);
    } while (ok);
    if (closedir(dir) || !ok) return false;
    qsort(archive->ids, archive->count, sizeof(archive->ids[0]), compare_ids);
    return true;
}

static bool name_for(char *path, uint32_t id, bool staged)
{
    int n = snprintf(path, PATH_CAP, MESSAGE_ARCHIVE_ROOT "/%s%08lx.%s",
                     staged ? "." : "", (unsigned long)id, staged ? "tmp" : "ddm");
    return n > 0 && n < PATH_CAP;
}

static bool absent(const char *path)
{
    struct stat st;
    return path_stat(path, &st) && errno == ENOENT;
}

static int read_header(const char *path, message_header_t *header)
{
    struct stat st;
    if (path_stat(path, &st) || !S_ISREG(st.st_mode)) return -1;
    int fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    if (read(fd, header, sizeof *header) == sizeof *header &&
        message_header_valid(header) &&
        st.st_size == (off_t)(sizeof *header + header->size)) return fd;
    close(fd);
    return -1;
}

size_t message_archive_read_idle(const message_archive_t *archive, unsigned ordinal,
                                 uint8_t *dst, size_t capacity, bool (*busy)(void))
{
    char path[PATH_CAP];
    if (!archive || !dst || ordinal >= archive->count ||
        !name_for(path, archive->ids[ordinal], false)) return 0;
    message_header_t header;
    int fd = read_header(path, &header);
    if (fd < 0) return 0;
    bool ok = header.size <= capacity;
    for (size_t offset = 0; ok && offset < header.size;) {
        size_t n = header.size - offset;
        if (busy && n > 4096) n = 4096;
        ok = (!busy || !busy()) && read(fd, dst + offset, n) == (ssize_t)n;
        offset += n;
    }
    if (close(fd) || !ok) return 0;
    return message_header(dst, header.size).checksum == header.checksum ? header.size : 0;
}

size_t message_archive_read(const message_archive_t *archive, unsigned ordinal,
                            uint8_t *dst, size_t capacity)
{
    return message_archive_read_idle(archive, ordinal, dst, capacity, NULL);
}

static bool verify_stage(message_archive_t *archive, const char *path,
                         const message_header_t *expected, const uint8_t *data)
{
    message_header_t stored;
    int fd = read_header(path, &stored);
    if (fd < 0) return false;
    bool ok = !memcmp(&stored, expected, sizeof stored);
    for (size_t at = 0; ok && at < stored.size; at += sizeof archive->scratch) {
        size_t n = stored.size - at;
        if (n > sizeof archive->scratch) n = sizeof archive->scratch;
        ok = read(fd, archive->scratch, n) == (ssize_t)n &&
             !memcmp(archive->scratch, data + at, n);
    }
    return !close(fd) && ok;
}

bool message_archive_has_room(const message_archive_t *archive)
{
    return archive && archive->next && archive->next <= INT32_MAX && archive->count < MESSAGE_LIMIT &&
           atomic_load(&room) >= charge_for(MAX_SAMPLES);
}

bool message_archive_append(message_archive_t *archive, const uint8_t *data, size_t length)
{
    if (!data || !length || length > MAX_SAMPLES || !message_archive_has_room(archive) ||
        !reserve(charge_for(length)) || !ensure_directory()) return false;
    uint32_t id = archive->next++;
    char tmp[PATH_CAP], path[PATH_CAP];
    if (!name_for(tmp, id, true) || !name_for(path, id, false) || !absent(path)) return false;
    int fd = open(tmp, O_CREAT | O_EXCL | O_WRONLY, 0600);
    if (fd < 0) return false;
    const message_header_t header = message_header(data, length);
    bool staged = write(fd, &header, sizeof header) == sizeof header &&
                  write(fd, data, length) == (ssize_t)length && !fsync(fd);
    // The application is the only writer in this directory. Never recycle
    // a committed name or an unfinished stage, including after power loss.
    if (close(fd) || !staged || !verify_stage(archive, tmp, &header, data) ||
        !absent(path) || rename(tmp, path)) return false;
    archive->ids[archive->count++] = id;
    return true;
}
