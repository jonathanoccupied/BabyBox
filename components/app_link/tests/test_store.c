// SPDX-License-Identifier: Apache-2.0
#define TEST_STORE_MAIN 1
#include "test_store_sdk.h"
#include "media_store.h"
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <sys/stat.h>

#define MIB (1024u * 1024u)
#define A "0123456789abcdef0123456789abcdef"
#define B "ffffffffffffffffffffffffffffffff"
#define C "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"
#define ROOT "nand/xiaote/"
#define INDEX ROOT "catalog.bin"
#define NEW_INDEX ROOT ".catalog.tmp"
#define STAGE ROOT ".asset.tmp"
#define VOICES ROOT "voices.bin"
#define NEW_VOICES ROOT ".voices.tmp"
#define NEW_LESSONS ROOT "lessons.bin.tmp"
#define NEW_RESULTS ROOT "results.bin.tmp"
#define JSON "[{\"name\":\"火车\"}]"

static size_t volume = 128 * MIB, available = 100 * MIB;
static bool mounted, fail_alloc, fail_mutex, fail_rename, fail_sync, short_write;
static bool truncate_on_sync, corrupt_on_sync, fail_open, interrupt_write;
static unsigned writes, renames, scans;
static bool playing;
static uint8_t content[55023];
static bool interrupt_preview, fail_read;
static bool unreadable_snapshot, partial_snapshot;
static size_t preview_reads;
static void (*during_preview)(void);

bool link_playing(void) { return playing; }

bool nand_mount_existing(size_t *total, size_t *free_bytes)
{
    assert(!playing);
    ++scans;
    *total = volume;
    *free_bytes = available;
    return mounted;
}

SemaphoreHandle_t xSemaphoreCreateMutex(void)
{
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    return fail_mutex ? NULL : &lock;
}

void *heap_caps_malloc(size_t bytes, unsigned caps)
{
    assert(caps & MALLOC_CAP_SPIRAM);
    return fail_alloc ? NULL : malloc(bytes);
}

int mock_fsync(int fd)
{
    if (truncate_on_sync) assert(ftruncate(fd, 1) == 0);
    if (corrupt_on_sync) assert(pwrite(fd, "!", 1, 13) == 1);
    return fail_sync ? -1 : fsync(fd);
}
FILE *mock_fopen(const char *path, const char *mode)
{
    if (unreadable_snapshot && !strcmp(mode, "rb")) return fopen(path, "ab");
    if (partial_snapshot && !strcmp(mode, "rb")) {
        // The file's stat still reports the full length. Simulate losing
        // access after the header and one byte of the payload.
        FILE *in = fopen(path, "rb"), *out = fopen(ROOT ".short-read", "wb");
        uint8_t prefix[13];
        assert(in && out && fread(prefix, 1, sizeof prefix, in) == sizeof prefix);
        assert(!fclose(in) && fwrite(prefix, 1, sizeof prefix, out) == sizeof prefix);
        assert(!fclose(out));
        in = fopen(ROOT ".short-read", "rb");
        assert(in && !unlink(ROOT ".short-read"));
        return in;
    }
    return fail_open ? NULL : fopen(path, mode);
}
int mock_open(const char *path, int flags)
{
    assert(flags == O_RDONLY && !strcmp(path, ROOT C));
    return fail_open ? -1 : open(path, flags);
}
ssize_t mock_read(int fd, void *dst, size_t count)
{
    assert(count && count <= 4096 && !playing);
    if (fail_read) return -1;
    ssize_t n = read(fd, dst, count);
    if (n > 0) preview_reads += (size_t)n;
    if (during_preview) {
        void (*hook)(void) = during_preview;
        during_preview = NULL;
        hook();
    }
    if (interrupt_preview && preview_reads > 4) playing = true;
    return n;
}
int mock_rename(const char *from, const char *to)
{
    ++renames;
    return fail_rename ? -1 : rename(from, to);
}
size_t mock_fwrite(const void *p, size_t size, size_t count, FILE *out)
{
    ++writes;
    if (interrupt_write && count >= 4096) playing = true;
    return short_write ? 0 : fwrite(p, size, count, out);
}

static void put(const char *path)
{
    FILE *out = fopen(path, "wb");
    assert(out && fwrite("keep", 1, 4, out) == 4 && !fclose(out));
}
static bool exists(const char *path) { return access(path, F_OK) == 0; }

static void invalidate_room(void)
{
    // An actual staging failure leaves the volume's remaining space unknown.
    fail_open = true;
    assert(!media_store_begin(C, 1));
    fail_open = false;
}

static void startup(void)
{
    char empty[4];
    assert(!media_store_start() && !media_store_budget());
    assert(media_store_load(empty, sizeof empty) == -1 && !media_store_save("[]", 2));
    assert(media_store_voice_load(empty, sizeof empty) == -2 && !media_store_voice_save("x", 1));
    assert(!media_store_open(A, 4) && !media_store_begin(A, 4));
    size_t bytes = 123;
    assert(!media_store_preview(A, empty, sizeof empty, &bytes) && !bytes);
    assert(!media_store_has(A, 4));
    media_store_close();
    mounted = true;
    volume = 0;
    assert(!media_store_start());
    volume = 128 * MIB;
    available = volume + 1;
    assert(!media_store_start());
    available = 32 * MIB;
    assert(!media_store_start());
    available = 100 * MIB;
    put("nand/xiaote");
    assert(!media_store_start());
    assert(!unlink("nand/xiaote"));
    fail_mutex = true;
    assert(!media_store_start());
    fail_mutex = false;
    put("nand/system");
    put(STAGE);
    put(NEW_VOICES);
    put(NEW_INDEX);
    put(INDEX);
    fail_alloc = true;
    assert(!media_store_start());
    fail_alloc = false;
    assert(media_store_start() && media_store_start());
    assert(!exists(NEW_VOICES));
    assert(!exists(STAGE) && media_store_load(empty, sizeof empty) == -1);
    unsigned initial = scans;
    assert(media_store_budget() == 48 * MIB);
    assert(scans == initial);
    invalidate_room();
    playing = true;
    assert(!media_store_budget() && !media_store_begin(A, 12) && scans == initial);
    playing = false;
    volume = 64 * MIB;
    available = 60 * MIB;
    assert(media_store_budget() == 32 * MIB);
    assert(scans == initial + 1);
    invalidate_room();
    available = 16 * MIB;
    assert(!media_store_budget() && !media_store_begin(A, 1));
    volume = 128 * MIB;
    available = 32 * MIB;
    assert(!media_store_budget() && !media_store_begin(A, 1));
    available = 100 * MIB;
    mounted = false;
    assert(!media_store_budget() && !media_store_begin(A, 8));
    mounted = true;
    assert(media_store_budget() == 48 * MIB);
}

static void catalog(void)
{
    char out[128];
    assert(!media_store_save(NULL, 2) && !media_store_save("", 0));
    assert(!media_store_save("a\0", 2) && !media_store_save("x", 240 * 1024 + 1));
    unsigned checks = scans;
    assert(media_store_save(JSON, strlen(JSON)));
    unsigned before = writes;
    assert(media_store_save(JSON, strlen(JSON)) && writes == before && scans == checks);
    assert(media_store_load(NULL, 2) == -1 && media_store_load(out, 2) == -1);
    assert(media_store_load(out, sizeof out) == (int)strlen(JSON) && !strcmp(out, JSON));
    assert(media_store_load(out, strlen(JSON)) == (int)strlen(JSON));
    fail_rename = true;
    assert(!media_store_save("[]", 2));
    fail_rename = false;
    assert(media_store_load(out, sizeof out) == -1); // revoked titles must not return
    assert(media_store_save("[]", 2));
    char *large = malloc(240 * 1024);
    assert(large);
    memset(large, ' ', 240 * 1024);
    memcpy(large, "[]", 2);
    assert(media_store_save(large, 240 * 1024));
    before = writes;
    assert(media_store_save(large, 240 * 1024) && before == writes);
    free(large);
    fail_open = true;
    assert(media_store_load(out, sizeof out) == -1 && !media_store_save("[]", 2));
    fail_open = false;
    assert(media_store_save("[]", 2));
    assert(media_store_load(out, sizeof out) == 2 && !strcmp(out, "[]"));
    FILE *fp = fopen(INDEX, "r+b");
    assert(fp && !fseek(fp, -1, SEEK_END) && fputc('}', fp) != EOF && !fclose(fp));
    assert(media_store_load(out, sizeof out) == -1);
    assert(media_store_save(JSON, strlen(JSON)));
    fail_sync = true;
    assert(!media_store_save("[]", 2));
    fail_sync = false;
    assert(media_store_load(out, sizeof out) == -1);
    assert(media_store_save(JSON, strlen(JSON)));
    invalidate_room();
    available = 32 * MIB;
    checks = scans;
    assert(media_store_save(JSON, strlen(JSON)) && scans == checks);
    assert(!media_store_save("[]", 2) && media_store_load(out, sizeof out) == -1);
    available = 100 * MIB;
    assert(media_store_save("[]", 2));
    truncate_on_sync = true;
    assert(!media_store_save(JSON, strlen(JSON)));
    truncate_on_sync = false;
    assert(media_store_save("[]", 2));
    short_write = true;
    assert(!media_store_save(JSON, strlen(JSON)));
    assert(media_store_load(out, sizeof out) == -1 && !exists(NEW_INDEX));
    short_write = false;
    assert(media_store_save("[]", 2));
}

static void verify_voices(void)
{
    uint8_t bytes[9] = {[8] = 0xa5};
    assert(media_store_voice_load(bytes, sizeof bytes) == 8);
    assert(!memcmp(bytes, content, 8) && bytes[8] == 0xa5);
    char json[3];
    assert(media_store_load(json, sizeof json) == 2 && !strcmp(json, "[]"));
}

static void voice_integrity(void)
{
    enum { MAX_BYTES = 400 * 1024 };
    uint8_t *src = calloc(MAX_BYTES, 1), *dst = malloc(MAX_BYTES);
    assert(src && dst);
    src[MAX_BYTES - 1] = 9;
    assert(!media_store_voice_save(NULL, 8) && !media_store_voice_save(src, 0));
    assert(!media_store_voice_save(src, MAX_BYTES + 1) && !media_store_voice_save(src, SIZE_MAX));
    assert(media_store_voice_load(dst, MAX_BYTES) == -1);
    assert(media_store_voice_save(src, MAX_BYTES));
    assert(media_store_voice_load(NULL, MAX_BYTES) == -1);
    assert(media_store_voice_load(dst, MAX_BYTES - 1) == -1);
    assert(media_store_voice_load(dst, MAX_BYTES) == MAX_BYTES && !memcmp(src, dst, MAX_BYTES));
    unsigned before = writes;
    assert(media_store_voice_save(src, MAX_BYTES) && writes == before);
    free(src);
    free(dst);
    assert(media_store_voice_save(content, 8));
    FILE *fp = fopen(VOICES, "r+b");
    assert(fp && !fseek(fp, -1, SEEK_END) && fputc(0, fp) != EOF && !fclose(fp));
    uint8_t out[8];
    assert(media_store_voice_load(out, sizeof out) == -1);
    assert(media_store_voice_save(content, 8));
    fp = fopen(VOICES, "ab");
    assert(fp && fputc(0, fp) != EOF && !fclose(fp));
    assert(media_store_voice_load(out, sizeof out) == -1);
    put(VOICES);
    assert(media_store_voice_load(out, sizeof out) == -1);
    assert(!unlink(VOICES) && !link(INDEX, VOICES));
    assert(media_store_voice_load(out, sizeof out) == -1); // Wrong snapshot magic.
    assert(!unlink(VOICES));
    assert(media_store_voice_save(content, 8));
    verify_voices();
}

static void voice_failures(void)
{
    bool *read_faults[] = {&fail_open, &unreadable_snapshot, &partial_snapshot};
    for (size_t i = 0; i < sizeof read_faults / sizeof read_faults[0]; ++i) {
        uint8_t bytes[8];
        char json[8];
        *read_faults[i] = true;
        assert(media_store_voice_load(bytes, sizeof bytes) == -2);
        assert(media_store_load(json, sizeof json) == -1);
        *read_faults[i] = false;
        verify_voices();
    }
    bool *faults[] = {&fail_rename, &fail_open, &fail_sync, &truncate_on_sync, &short_write,
                      &corrupt_on_sync, &interrupt_write, &playing};
    for (size_t i = 0; i < sizeof faults / sizeof faults[0]; ++i) {
        *faults[i] = true;
        assert(!media_store_voice_save(content, sizeof content));
        *faults[i] = playing = false;
        assert(!exists(NEW_VOICES));
        verify_voices();
    }
    invalidate_room();
    available = 32 * MIB;
    assert(!media_store_voice_save(content, sizeof content));
    available = 100 * MIB;
    assert(media_store_budget());
    assert(media_store_begin(A, 8));
    assert(!media_store_voice_save(content, 8) && media_store_voice_load(content, 8) == -2);
    assert(media_store_finish(false));
    assert(!symlink(INDEX, NEW_VOICES));
    assert(!media_store_voice_save(content, sizeof content) && !unlink(NEW_VOICES));
    put(NEW_INDEX);
    uint8_t out[8];
    assert(media_store_voice_load(out, sizeof out) == 8 && !memcmp(out, content, 8));
    assert(!unlink(NEW_INDEX));
    verify_voices();
}

static void publish(const char *asset, size_t n)
{
    assert(media_store_begin(asset, n));
    assert(media_store_write(content, 1));
    assert(media_store_write(content + 1, n - 1));
    assert(media_store_finish(true) && media_store_has(asset, n));
}

static void cached_room(void)
{
    invalidate_room();
    available = 36 * MIB;
    size_t first = media_store_budget();
    assert(first > 3 * MIB && first < 4 * MIB);
    unsigned initial = scans;
    // The application must reserve space for LittleFS metadata and CTZ
    // pointers. Reserving the entire logical room leaves no second write.
    assert(!media_store_begin(A, available - 32 * MIB - MIB / 2));
    assert(media_store_begin(A, first) && media_store_finish(false));
    assert(!media_store_begin(B, 1) && scans == initial);
    playing = true;
    assert(!media_store_budget() && scans == initial);
    playing = false;
    available = 100 * MIB;
    assert(media_store_budget() == 48 * MIB && scans == initial + 1);
    initial = scans;
    for (int i = 0; i < 8; ++i) {
        assert(media_store_begin(A, 1024) && media_store_write(content, 1024));
        assert(media_store_finish(false));
        assert(media_store_budget() == 48 * MIB);
    }
    assert(scans == initial);
}

static void boundaries(void)
{
    const char *invalid[] = {NULL, "", "123", "../system", "0123456789ABCDEF0123456789ABCDEF",
                             "0123456789abcdef0123456789abcde/", A "a"};
    for (size_t i = 0; i < sizeof invalid / sizeof *invalid; ++i) {
        assert(!media_store_begin(invalid[i], 5));
        assert(!media_store_has(invalid[i], 5));
        assert(!media_store_open(invalid[i], 5));
    }
    assert(!media_store_write(content, 2) && !media_store_finish(true));
    assert(!media_store_begin(A, 0) && !media_store_begin(A, SIZE_MAX));
    assert(!media_store_begin(A, 48 * MIB + 1));
    assert(!media_store_open(A, 0) && !media_store_open(A, SIZE_MAX));
    fail_open = true;
    assert(!media_store_begin(A, 12));
    fail_open = false;
    assert(media_store_budget());
    assert(media_store_begin(A, 10));
    char json[64];
    assert(media_store_load(json, sizeof json) == -1 && !media_store_save("[]", 2));
    assert(!media_store_write(NULL, 1) && !media_store_write(content, 1));
    assert(!media_store_finish(true));
    assert(media_store_budget());
    assert(media_store_begin(A, 10) && !media_store_write(content, 0));
    assert(media_store_finish(false));
    assert(media_store_budget());
    assert(media_store_begin(A, 10));
    assert(!media_store_begin(B, 10) && !media_store_has(A, 10));
    assert(!media_store_open(A, 10));
    assert(media_store_write(content, 7));
    assert(!media_store_finish(true) && !exists(STAGE));
    assert(media_store_budget());
    assert(media_store_begin(A, 10) && media_store_write(content, 10));
    assert(!media_store_write(content, 1));
    assert(!media_store_finish(true) && !exists(ROOT A));
    assert(media_store_budget());
    assert(media_store_begin(A, 10) && media_store_write(content, 10));
    assert(media_store_finish(false) && !exists(ROOT A));
    publish(A, sizeof content);
    assert(!media_store_has(A, 2) && !media_store_open(A, 2));
    for (unsigned i = 0; i < 4; ++i) {
        assert(media_store_budget());
        assert(media_store_begin(A, 12));
        short_write = i == 0;
        fail_sync = i == 1;
        fail_rename = i == 2;
        truncate_on_sync = i == 3;
        assert(media_store_write(content, 12) == !short_write);
        assert(!media_store_finish(true));
        short_write = fail_sync = fail_rename = truncate_on_sync = false;
        assert(media_store_has(A, sizeof content) && !exists(STAGE));
    }
    available = 32 * MIB;
    assert(media_store_budget() == sizeof content);
    assert(!media_store_begin(B, 10));
    available = 100 * MIB;
    assert(media_store_budget() == 48 * MIB);
    assert(!media_store_begin(B, 48 * MIB - sizeof content + 1));
    publish(B, 17);
}

static bool keep(const char *asset, size_t bytes, void *context)
{
    if (!strcmp(asset, A)) assert(bytes == sizeof content);
    else if (!strcmp(asset, B)) assert(bytes == 17);
    else assert(!strcmp(asset, C) && bytes == 8);
    return context && !strcmp(asset, context);
}

static void *consumer(void *arg)
{
    (void)arg;
    uint8_t buf[4093];
    size_t pos = 0;
    while (pos < sizeof content) {
        int n = media_store_read(buf, sizeof buf);
        assert(n > 0 && n <= (int)sizeof buf && (size_t)n <= sizeof content - pos);
        assert(!memcmp(buf, content + pos, (size_t)n));
        pos += (size_t)n;
    }
    assert(!media_store_read(buf, sizeof buf));
    return NULL;
}

static void pins(void)
{
    put(ROOT "note.txt");
    put(ROOT A ".bak");
    put(ROOT "FEDCBA9876543210FEDCBA9876543210");
    assert(!mkdir(ROOT "abcdeabcdeabcdeabcdeabcdeabcdeab", 0700));
    fail_open = true;
    assert(!media_store_open(A, sizeof content));
    fail_open = false;
    assert(media_store_open(A, sizeof content));
    unsigned checked = scans;
    invalidate_room();
    assert(!media_store_budget() && scans == checked);
    media_store_close();
    assert(media_store_budget() && scans == checked + 1);
    assert(media_store_open(A, sizeof content));
    assert(media_store_begin(A, 7) && media_store_write(content, 7));
    assert(!media_store_finish(true) && media_store_has(A, sizeof content));
    assert(!media_store_open(B, 17));
    assert(media_store_read(NULL, 1) < 0 && media_store_read(content, 0) < 0);
    pthread_t thread;
    assert(!pthread_create(&thread, NULL, consumer, NULL));
    publish(C, 8);
    media_store_prune(keep, C);
    assert(!pthread_join(thread, NULL));
    assert(!exists(ROOT B) && exists(ROOT C) && exists(ROOT A));
    media_store_close();
    media_store_close();
    assert(media_store_read(content, 1) < 0);
    assert(media_store_open(C, 8));
    put(ROOT C);
    uint8_t buf[10];
    assert(media_store_read(buf, 8) == -1);
    media_store_close();
    publish(C, 8);
    media_store_prune(keep, NULL);
    assert(!exists(ROOT A) && !exists(ROOT C));
    assert(exists(ROOT "note.txt") && exists(ROOT A ".bak") && exists("nand/system"));
    assert(exists(ROOT "FEDCBA9876543210FEDCBA9876543210") && exists(INDEX));
}

enum { MAX_JPEG = 196608, MAX_PACKET = 4 + 3200 + MAX_JPEG };
static uint8_t movie[MAX_PACKET + 1608], first[MAX_PACKET + 1];
static size_t movie_size;

static size_t packet(uint8_t *data, bool fast, size_t jpeg)
{
    const size_t prefix = fast ? 1604 : 3204;
    const size_t size = prefix + jpeg;
    for (size_t i = 0; i < size; ++i) data[i] = (uint8_t)(i * 31);
    data[0] = (uint8_t)jpeg;
    data[1] = (uint8_t)(jpeg >> 8);
    data[2] = (uint8_t)(jpeg >> 16);
    data[3] = fast ? 0x80 : 0;
    data[prefix] = data[size - 2] = 0xff;
    data[prefix + 1] = 0xd8;
    data[size - 1] = 0xd9;
    return size;
}

static void publish_movie(size_t size)
{
    assert(media_store_begin(C, size) && media_store_write(movie, size));
    assert(media_store_finish(true));
    movie_size = size;
}

static bool remove_all(const char *asset, size_t size, void *arg)
{
    (void)asset; (void)size; (void)arg;
    return false;
}

static void concurrent_access(void)
{
    size_t n = 1;
    assert(!media_store_preview(C, first, sizeof first, &n) && n == 0);
    media_store_prune(remove_all, NULL);
    assert(media_store_begin(C, 8) && media_store_write(content, 8));
    assert(!media_store_finish(true) && media_store_has(C, movie_size));
    assert(media_store_open(C, movie_size));
    uint8_t head[5];
    assert(media_store_read(head, sizeof head) == sizeof head && !memcmp(head, movie, sizeof head));
}

static void previews(void)
{
    size_t bytes = 1;
    assert(!media_store_preview("../system", first, sizeof first, &bytes) && !bytes);
    assert(!media_store_preview(C, NULL, sizeof first, &bytes));
    assert(!media_store_preview(C, first, sizeof first, NULL));
    assert(media_store_begin(C, 10) && media_store_write(content, 10));
    assert(!media_store_preview(C, first, sizeof first, &bytes) && !bytes);
    assert(media_store_finish(false));
    for (int fast = 0; fast < 2; ++fast) {
        size_t n = packet(movie, fast, fast ? 4 : MAX_JPEG);
        const size_t next = packet(movie + n, true, 4);
        publish_movie(n + next);
        assert(!media_store_preview(C, first, n - 1, &bytes) && !bytes);
        preview_reads = 0;
        first[n] = 42;
        assert(media_store_preview(C, first, n, &bytes) && bytes == n);
        assert(!memcmp(first, movie, n) && first[n] == 42 && preview_reads == n);
    }
    const size_t n = packet(movie, true, 16384);
    publish_movie(n);
    fail_open = true;
    assert(!media_store_preview(C, first, sizeof first, &bytes) && !bytes);
    fail_open = false;
    fail_read = true;
    assert(!media_store_preview(C, first, sizeof first, &bytes) && !bytes);
    fail_read = false;
    preview_reads = 0;
    interrupt_preview = true;
    assert(!media_store_preview(C, first, sizeof first, &bytes) && !bytes);
    assert(playing && preview_reads < n);
    assert(!media_store_preview(C, first, sizeof first, &bytes) && !bytes);
    interrupt_preview = playing = false;
    during_preview = concurrent_access;
    assert(media_store_preview(C, first, sizeof first, &bytes) && bytes == n && !during_preview);
    assert(!memcmp(first, movie, n));
    assert(media_store_read(first, 32) == 32 && !memcmp(first, movie + 5, 32));
    media_store_close();
    publish_movie(n - 1);
    assert(!media_store_preview(C, first, sizeof first, &bytes) && !bytes);
    const size_t bad[] = {2, 3, 1604, 1605, n - 2, n - 1};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i) {
        movie[bad[i]] ^= 0x7f;
        publish_movie(n);
        assert(!media_store_preview(C, first, sizeof first, &bytes) && !bytes);
        movie[bad[i]] ^= 0x7f;
    }
    publish_movie(packet(movie, true, MAX_JPEG + 1));
    assert(!media_store_preview(C, first, sizeof first, &bytes) && !bytes);
    movie[0] = 3;
    movie[1] = movie[2] = 0;
    publish_movie(1607);
    assert(!media_store_preview(C, first, sizeof first, &bytes) && !bytes);
    media_store_prune(remove_all, NULL);
    assert(!exists(ROOT C));
}

static void verify_learning(void)
{
    uint8_t buf[8];
    assert(media_store_learning_load(false,buf,sizeof buf)==7 && !memcmp(buf,"results",7));
    assert(media_store_learning_load(true,buf,sizeof buf)==4 && !memcmp(buf,"deck",4));
}
static void legacy_lesson_cache(void)
{
    // Simulate an upgrade with a valid pre-Doubao lesson and unsent results.
    // Both snapshots have independent versions. The payload checksum stays valid.
    const uint32_t legacy = UINT32_C(0x314C4458);
    FILE *fp = fopen(ROOT "lessons.bin", "r+b");
    assert(fp && fwrite(&legacy, sizeof legacy, 1, fp) == 1);
    assert(fclose(fp) == 0);
    uint8_t buf[8];
    fp = fopen(ROOT "results.bin", "rb");
    uint32_t version = 0;
    assert(fp && fread(&version, sizeof version, 1, fp) == 1);
    assert(fclose(fp) == 0 && version == UINT32_C(0x31524458));
    assert(media_store_learning_load(true, buf, sizeof buf) == -1);
    assert(media_store_learning_load(false, buf, sizeof buf) == 7);
    assert(!memcmp(buf, "results", 7));
    assert(media_store_learning_save(true, "deck", 4));
    verify_learning();
}

static void learning_integrity(void)
{
    assert(media_store_learning_load(true,content,sizeof content)==-1);
    assert(!media_store_learning_save(true,content,524321));
    assert(!media_store_learning_save(false,content,65537));
    assert(media_store_learning_save(false,"results",7));
    assert(media_store_learning_save(true,"deck",4));
    legacy_lesson_cache();
    fail_rename=true;
    assert(!media_store_learning_save(false,"try",3));
    fail_rename=false;
    interrupt_write=true;
    assert(!media_store_learning_save(true,content,sizeof content) && playing);
    playing=interrupt_write=false;
    assert(media_store_budget());
    verify_learning();
    partial_snapshot=true;
    uint8_t dest[8];
    assert(media_store_learning_load(false,dest,sizeof dest)==-2);
    partial_snapshot=false;
    playing=true;
    assert(media_store_learning_load(true,dest,sizeof dest)==-2);
    playing=false;
}
int main(int argc, char **argv)
{
    for (size_t i = 0; i < sizeof content; ++i) content[i] = (uint8_t)(i * 37);
    if (argc == 2 && !strcmp(argv[1], "restart")) {
        mounted = true;
        assert(exists(STAGE) && media_store_start());
        assert(!exists(NEW_VOICES));
        assert(!exists(NEW_LESSONS) && !exists(NEW_RESULTS));
        verify_voices();
        verify_learning();
        assert(!exists(STAGE) && !exists(ROOT C) && media_store_has(A, sizeof content));
        char json[64];
        assert(media_store_load(json, sizeof json) == 2 && !strcmp(json, "[]"));
        assert(media_store_open(A, sizeof content));
        consumer(NULL);
        media_store_close();
        puts("NAND restart retained committed asset and index, discarded unfinished replacement PASS");
        return 0;
    }
    startup();
    catalog();
    voice_integrity();
    voice_failures();
    cached_room();
    boundaries();
    pins();
    previews();
    learning_integrity();
    verify_voices();
    put(NEW_VOICES); // A power loss leaves an unrelated partial recording index.
    put(NEW_LESSONS);
    put(NEW_RESULTS);
    publish(A, sizeof content);
    assert(media_store_begin(C, 100) && media_store_write(content, 50));
    assert(renames && writes);
    puts("NAND store quota, atomic publication, revocation, pinning and concurrent reads PASS");
}
