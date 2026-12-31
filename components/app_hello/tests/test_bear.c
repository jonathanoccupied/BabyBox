// SPDX-License-Identifier: Apache-2.0
#include "bear_image.h"
#include "esp_jpeg_dec.h"
#include "test_bear_sdk.h"
#include <assert.h>
#include <errno.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define FRAME(i) const uint8_t bear_##i[] = {255,216,i,255,217}; const uint32_t bear_##i##_length = 5
FRAME(0); FRAME(1); FRAME(2); FRAME(3); FRAME(4); FRAME(5);
FRAME(6); FRAME(7); FRAME(8); FRAME(9); FRAME(10); FRAME(11);
FRAME(12); FRAME(13); FRAME(14); FRAME(15); FRAME(16); FRAME(17);
FRAME(18); FRAME(19); FRAME(20); FRAME(21); FRAME(22); FRAME(23);
FRAME(24); FRAME(25); FRAME(26); FRAME(27); FRAME(28); FRAME(29);
FRAME(30); FRAME(31); FRAME(32); FRAME(33); FRAME(34); FRAME(35);
FRAME(36); FRAME(37); FRAME(38); FRAME(39); FRAME(40); FRAME(41);
FRAME(42); FRAME(43); FRAME(44); FRAME(45); FRAME(46); FRAME(47);

enum { FRAME_BYTES = 480 * 480 * 2 };
static unsigned limit = 6, allocated;
static size_t free_before = 12 * 1024 * 1024;
static atomic_uint decodes, slow, failure;
static atomic_bool stall, blocked;
static bool task_failure, no_lock, no_memory, no_signal;
static atomic_uint decoded[48];
struct test_sem { pthread_mutex_t lock; pthread_cond_t signal; bool ready; };
static struct test_sem notify = {PTHREAD_MUTEX_INITIALIZER, PTHREAD_COND_INITIALIZER, false};

size_t heap_caps_get_free_size(unsigned caps)
{
    assert(caps & MALLOC_CAP_SPIRAM);
    if (no_memory) return 4 * 1024 * 1024;
    return free_before - allocated * FRAME_BYTES;
}
void *heap_caps_aligned_alloc(size_t align, size_t size, unsigned caps)
{
    assert(align == 16 && size == FRAME_BYTES && (caps & MALLOC_CAP_SPIRAM));
    if (allocated >= limit) return NULL;
    ++allocated;
    assert(free_before - allocated * FRAME_BYTES >= 4 * 1024 * 1024 + 12 * 1024);
    return aligned_alloc(align, size);
}
void heap_caps_free(void *memory) { free(memory); }
static SemaphoreHandle_t new_semaphore(void)
{
    struct test_sem *s = calloc(1, sizeof *s);
    assert(s && !pthread_mutex_init(&s->lock, NULL) && !pthread_cond_init(&s->signal, NULL));
    return s;
}
SemaphoreHandle_t xSemaphoreCreateBinary(void)
{
    return no_signal ? NULL : new_semaphore();
}
SemaphoreHandle_t xSemaphoreCreateMutex(void)
{
    if (no_lock) return NULL;
    struct test_sem *s = new_semaphore();
    s->ready = true;
    return s;
}
void vSemaphoreDelete(SemaphoreHandle_t s)
{
    pthread_cond_destroy(&s->signal);
    pthread_mutex_destroy(&s->lock);
    free(s);
}
int xSemaphoreTake(SemaphoreHandle_t s, uint32_t timeout)
{
    assert(timeout == portMAX_DELAY || timeout <= 2);
    pthread_mutex_lock(&s->lock);
    struct timespec deadline;
    clock_gettime(CLOCK_REALTIME, &deadline);
    deadline.tv_nsec += (timeout % 1000) * 1000000L;
    deadline.tv_sec += timeout / 1000 + deadline.tv_nsec / 1000000000L;
    deadline.tv_nsec %= 1000000000L;
    while (!s->ready && timeout) {
        int rc = pthread_cond_timedwait(&s->signal, &s->lock, &deadline);
        if (rc == ETIMEDOUT) break;
        assert(!rc);
    }
    bool got = s->ready;
    s->ready = false;
    pthread_mutex_unlock(&s->lock);
    return got;
}
void xSemaphoreGive(SemaphoreHandle_t s)
{
    pthread_mutex_lock(&s->lock);
    s->ready = true;
    pthread_cond_signal(&s->signal);
    pthread_mutex_unlock(&s->lock);
}
static void (*worker)(void *);
static void *run(void *arg) { worker(arg); return NULL; }
int xTaskCreateWithCaps(void (*fn)(void *), const char *name, unsigned stack, void *arg,
                        unsigned priority, TaskHandle_t *out, unsigned caps)
{
    assert(name && priority < 5 && (caps & MALLOC_CAP_SPIRAM) && stack <= 16384);
    if (task_failure) return 0;
    worker = fn;
    return pthread_create(out, NULL, run, arg) ? 0 : pdPASS;
}
void xTaskNotifyGive(TaskHandle_t task) { assert(task); xSemaphoreGive(&notify); }
uint32_t ulTaskNotifyTake(int clear, uint32_t timeout)
{
    assert(clear);
    return xSemaphoreTake(&notify, timeout);
}

jpeg_error_t jpeg_dec_open(jpeg_dec_config_t *cfg, jpeg_dec_handle_t *out)
{
    assert(cfg->output_type == JPEG_PIXEL_FORMAT_RGB565_LE && !cfg->block_enable);
    if (failure == 1) return JPEG_ERR_FAIL;
    if (failure == 6) return JPEG_ERR_OK; // missing handle
    *out = (void *)1;
    return JPEG_ERR_OK;
}
jpeg_error_t jpeg_dec_close(jpeg_dec_handle_t decoder)
{
    assert(decoder);
    return JPEG_ERR_OK;
}
jpeg_error_t jpeg_dec_parse_header(jpeg_dec_handle_t handle, jpeg_dec_io_t *io,
                                   jpeg_dec_header_info_t *header)
{
    assert(handle && io->inbuf_len == 5 && io->inbuf[2] < 48);
    if (failure == 2) return JPEG_ERR_BAD_DATA;
    *header = (jpeg_dec_header_info_t){failure == 3 ? 320 : 480, failure == 7 ? 240 : 480};
    return JPEG_ERR_OK;
}
jpeg_error_t jpeg_dec_get_outbuf_len(jpeg_dec_handle_t handle, int *size)
{
    assert(handle);
    if (failure == 8) return JPEG_ERR_BAD_DATA;
    *size = failure == 4 ? FRAME_BYTES + 2 : FRAME_BYTES;
    return JPEG_ERR_OK;
}
jpeg_error_t jpeg_dec_process(jpeg_dec_handle_t handle, jpeg_dec_io_t *io)
{
    assert(handle && io->outbuf && !((uintptr_t)io->outbuf % 16));
    if (failure == 5) {
        memset(io->outbuf, 0xcc, FRAME_BYTES / 2);
        return JPEG_ERR_FAIL;
    }
    if (slow) nanosleep(&(struct timespec){.tv_nsec = 90000000}, NULL);
    if (io->inbuf[2] == 25 && stall) {
        blocked = true;
        while (stall) nanosleep(&(struct timespec){.tv_nsec = 1000000}, NULL);
    }
    memset(io->outbuf, io->inbuf[2] + 1, FRAME_BYTES);
    io->out_size = failure == 9 ? 0 : FRAME_BYTES;
    decodes++;
    ++decoded[io->inbuf[2]];
    return JPEG_ERR_OK;
}

static const uint16_t *get(unsigned i)
{
    const uint16_t *p = NULL;
    for (unsigned retry = 0; !p && retry < 150; ++retry) p = bear_image(i);
    assert(p && p[0] == (i + 1) * 257 && p[480 * 480 - 1] == p[0]);
    return p;
}

static void prefetched(unsigned index)
{
    for (unsigned n = 0; n < 250 && !decoded[index]; ++n)
        nanosleep(&(struct timespec){.tv_nsec = 1000000}, NULL);
    assert(decoded[index]);
}

static void transitions(bool reverse)
{
    static const unsigned endpoints[] = {0, 8, 18, 0};
    for (unsigned path = 0; path < 3; ++path) {
        unsigned first = 24 + path * 8;
        unsigned source = endpoints[path + (reverse ? 1 : 0)];
        unsigned end = endpoints[path + (reverse ? 0 : 1)];
        get(source);
        get(first + (reverse ? 7 : 0));
        prefetched(first + (reverse ? 4 : 3));
        for (unsigned i = 1; i < 8; ++i) {
            unsigned index = first + (reverse ? 7 - i : i);
            prefetched(index);
            get(index);
            assert(decoded[index] == 1);
        }
        prefetched(end);
        get(end);
    }
}

int main(int argc, char **argv)
{
    assert(argc == 2 && BEAR_COUNT == 48 && !bear_image(48) && !bear_image(UINT32_MAX));
    if (!strcmp(argv[1], "forward") || !strcmp(argv[1], "reverse")) {
        transitions(!strcmp(argv[1], "reverse"));
        printf("Sequential transition prefetch %s PASS\n", argv[1]);
        return 0;
    }
    if (!strcmp(argv[1], "turn")) {
        get(8);
        get(35);
        prefetched(38);
        get(34);
        prefetched(32);
        get(33);
        get(32);
        get(33);
        prefetched(36);
        puts("Mid-transition reversal PASS");
        return 0;
    }
    if (!strcmp(argv[1], "interrupt")) {
        stall = true;
        const uint16_t *live = get(24);
        for (unsigned i = 0; i < 250 && !blocked; ++i)
            nanosleep(&(struct timespec){.tv_nsec = 1000000}, NULL);
        assert(blocked && !bear_image(47)); // a stale prefetch cannot block the UI
        stall = false;
        prefetched(44); // the new request and three frames in reverse order
        assert(decoded[47] && decoded[46] && decoded[45] && !decoded[26]);
        assert(live[0] == 25 * 257 && live[480 * 480 - 1] == live[0]);
        get(47);
        puts("Superseded prefetch preserves the borrowed frame and follows the new request PASS");
        return 0;
    }
    if (!strcmp(argv[1], "reserve"))
        free_before = 4 * 1024 * 1024 + 3 * FRAME_BYTES + 96 * 1024;
    if (!strcmp(argv[1], "single")) limit = 1;
    if (!strcmp(argv[1], "two")) limit = 2;
    if (!strcmp(argv[1], "failtask")) task_failure = true;
    if (!strcmp(argv[1], "nolock")) no_lock = true;
    if (!strcmp(argv[1], "nosignal")) no_signal = true;
    if (!strcmp(argv[1], "exhausted")) {
        no_memory = true;
        assert(!bear_image(0));
        no_memory = false;
        limit = 0;
        assert(!bear_image(0));
        limit = 2;
    }
    if (!strcmp(argv[1], "failures")) {
        limit = 1;
        for (failure = 1; failure <= 9; ++failure) assert(!bear_image(0));
        failure = 0;
    }
    const uint16_t *first = get(0);
    assert(first == get(0));
    if (limit == 1) {
        failure = 5;
        assert(!bear_image(1));
        assert(first[0] == 257 && first == get(0));
        failure = 0;
        assert(!bear_image(1));  // no free buffer yet, keep the last pose intact
        limit = 2;
        get(1);
        assert(worker);
    }
    if (!strcmp(argv[1], "reserve")) assert(allocated == 3);
    if (!strcmp(argv[1], "normal")) {
        assert(allocated == 6);
        assert(worker);
        // After preheating neutral, even a fast loud first syllable must hit.
        prefetched(2);
        prefetched(4);
        prefetched(5);
        prefetched(3);
        prefetched(1);
        get(3);
        get(5);
        for (unsigned i = 0; i < 5; i++) {
            get(0); get(3); get(5);
        }
        assert(decodes <= 6);
        const uint16_t *live = get(0);
        slow = 1;
        assert(!bear_image(18));
        assert(live[0] == 257 && live[480 * 480 - 1] == 257);
        slow = 0;
        get(18);
        for (unsigned n = 0; n < 100 && !decoded[19]; ++n)
            nanosleep(&(struct timespec){.tv_nsec = 1000000}, NULL);
        assert(decoded[19] == 1); // predicted next thinking frame
        get(19);
        get(16);
        for (unsigned n = 0; n < 100 && !decoded[17]; ++n)
            nanosleep(&(struct timespec){.tv_nsec = 1000000}, NULL);
        assert(decoded[17] == 1);
    }
    for (unsigned i = 0; i < BEAR_COUNT; ++i) get(i);
    for (unsigned i = BEAR_COUNT - 1; i >= 8; --i) get(i);
    assert(allocated <= 6);
    printf("Decoder and cache %s PASS\n", argv[1]);
}
