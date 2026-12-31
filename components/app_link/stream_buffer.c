// SPDX-License-Identifier: Apache-2.0
#include "stream_buffer.h"
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"
#include "freertos/semphr.h"

#define PSRAM (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
#define TAG "xiaote_prefetch"

enum {
    RING_BYTES = 384 * 1024, SMALL_RING_BYTES = 256 * 1024, PREFILL_BYTES = 160 * 1024,
    BLOCK = 4096, START_MS = 240, READ_MS = 1800,
    NAND_BLOCK = 16 * 1024, NAND_PREFILL_BYTES = 32 * 1024, NAND_START_MS = 80,
    STACK_BYTES = 12 * 1024, PRIORITY = 4,
};
enum { FAILED = -1, READING, FINISHED };

typedef struct {
    uint8_t *ring;
    size_t capacity, read_block, prefill_bytes;
    unsigned prefill_ms;
    int (*receive)(void *, size_t);
    TaskHandle_t producer;
    SemaphoreHandle_t readable, writable, done;
    atomic_bool cancel;
    atomic_int status;
    atomic_uint available;
    // Only the consumer updates these fields. Producer owns its own cursor.
    size_t head;
    bool started, timed_out;
    unsigned startup_ms, first_bytes, underruns;
    int64_t wait_us;
    // Published by the producer at shutdown via done.
    uint64_t received;
    unsigned max_receive_ms;
} buffer_t;

// Only the single media worker touches this pointer. The producer gets its
// instance as the task argument, and never references the global handle.
static buffer_t *current;

static void prefetch(void *arg)
{
    buffer_t *b = arg;
    size_t tail = 0;
    while (!atomic_load(&b->cancel)) {
        // Wait for a full block of free space, even if the last consumer
        // operation only took a four-byte frame header. No polling on pause.
        if (b->capacity - atomic_load(&b->available) < b->read_block) {
            xSemaphoreTake(b->writable, portMAX_DELAY);
            continue;
        }
        size_t room = b->capacity - tail;
        if (room > b->read_block) room = b->read_block;
        int64_t start = esp_timer_get_time();
        int n = b->receive(b->ring + tail, room);
        unsigned elapsed = (unsigned)((esp_timer_get_time() - start) / 1000);
        if (elapsed > b->max_receive_ms) b->max_receive_ms = elapsed;
        if (n <= 0 || (size_t)n > room) {
            atomic_store(&b->status, n == 0 ? FINISHED : FAILED);
            xSemaphoreGive(b->readable);
            break;
        }
        tail += (size_t)n;
        if (tail == b->capacity) tail = 0;
        b->received += (unsigned)n;
        // Publish only complete bytes. The consumer releases them after memcpy.
        atomic_fetch_add(&b->available, (unsigned)n);
        xSemaphoreGive(b->readable);
    }
    // The consumer deletes the parked WithCaps task synchronously; it does not
    // need to allocate a helper task when the heap is already under pressure.
    xSemaphoreGive(b->done);
    vTaskSuspend(NULL);
}

static void release(buffer_t *b)
{
    if (b->done) vSemaphoreDelete(b->done);
    if (b->readable) vSemaphoreDelete(b->readable);
    if (b->writable) vSemaphoreDelete(b->writable);
    if (b->ring) heap_caps_free(b->ring);
    free(b);
}

static bool start(int (*receive)(void *, size_t), bool local)
{
    if (current || !receive) return false;
    buffer_t *b = calloc(1, sizeof(*b));
    if (!b) return false;
    b->receive = receive;
    b->read_block = local ? NAND_BLOCK : BLOCK;
    b->prefill_bytes = local ? NAND_PREFILL_BYTES : PREFILL_BYTES;
    b->prefill_ms = local ? NAND_START_MS : START_MS;
    atomic_init(&b->available, 0);
    atomic_init(&b->status, READING);
    atomic_init(&b->cancel, false);
    b->capacity = RING_BYTES;
    b->ring = heap_caps_malloc(b->capacity, PSRAM);
    if (!b->ring) {
        b->capacity = SMALL_RING_BYTES;
        b->ring = heap_caps_malloc(b->capacity, PSRAM);
    }
    if (!b->ring || !(b->readable = xSemaphoreCreateBinary()) ||
        !(b->writable = xSemaphoreCreateBinary()) || !(b->done = xSemaphoreCreateBinary()) ||
        xTaskCreateWithCaps(prefetch, "media_rx", STACK_BYTES, b, PRIORITY,
                            &b->producer, PSRAM) != pdPASS) {
        release(b);
        return false;
    }
    current = b;
    return true;
}

bool stream_buffer_start(int (*receive)(void *, size_t))
{
    return start(receive, false);
}

bool stream_buffer_start_local(int (*receive)(void *, size_t))
{
    return start(receive, true);
}

static bool wait_for(buffer_t *b, size_t target, int64_t deadline)
{
    for (;;) {
        const int state = atomic_load(&b->status);
        if (state == FAILED) return false;
        if (state == FINISHED || atomic_load(&b->available) >= target) return true;
        int64_t left = deadline - esp_timer_get_time();
        if (left <= 0) return false;
        TickType_t ticks = pdMS_TO_TICKS((left + 999) / 1000);
        // Semaphores are wakeups only. Re-check the counter after a coalesced
        // or stale notification and always keep the original deadline.
        xSemaphoreTake(b->readable, ticks ? ticks : 1);
    }
}

int stream_buffer_read(void *dst, size_t bytes)
{
    buffer_t *b = current;
    if (!b || !dst || !bytes || b->timed_out) return -1;
    size_t want = bytes > BLOCK ? BLOCK : bytes;
    int64_t begin = esp_timer_get_time();
    if (!b->started) {
        b->started = true;
        wait_for(b, b->prefill_bytes, begin + b->prefill_ms * 1000);
        b->startup_ms = (unsigned)((esp_timer_get_time() - begin) / 1000);
        b->first_bytes = atomic_load(&b->available);
    }
    int64_t waited = 0;
    if (atomic_load(&b->status) == READING && atomic_load(&b->available) < want) {
        b->underruns++;
        waited = esp_timer_get_time();
    }
    bool ok = wait_for(b, want, begin + READ_MS * 1000);
    if (waited) b->wait_us += esp_timer_get_time() - waited;
    if (!ok) {
        b->timed_out = atomic_load(&b->status) != FAILED;
        atomic_store(&b->cancel, true);
        return -1;
    }
    size_t available = atomic_load(&b->available);
    size_t n = available < want ? available : want;
    if (!n) return 0;
    size_t first = b->capacity - b->head;
    if (first > n) first = n;
    memcpy(dst, b->ring + b->head, first);
    if (first < n) memcpy((uint8_t *)dst + first, b->ring, n - first);
    b->head += n;
    if (b->head >= b->capacity) b->head -= b->capacity;
    atomic_fetch_sub(&b->available, (unsigned)n);
    xSemaphoreGive(b->writable);
    return (int)n;
}

void stream_buffer_stop(void)
{
    buffer_t *b = current;
    if (!b) return;
    atomic_store(&b->cancel, true);
    xSemaphoreGive(b->writable);
    // An in-flight receive owns its file/socket until it returns or times out.
    // Deleting the task early would leave the TLS client in an unsafe state.
    xSemaphoreTake(b->done, portMAX_DELAY);
    vTaskDeleteWithCaps(b->producer);
    ESP_LOGI(TAG, "source=%s read_kib=%u prefill_kib=%u startup_ms=%u underruns=%u wait_ms=%u max_rx_ms=%u result=%s",
             b->read_block == NAND_BLOCK ? "nand" : "https", (unsigned)(b->received / 1024), b->first_bytes / 1024, b->startup_ms,
             b->underruns, (unsigned)(b->wait_us / 1000), b->max_receive_ms,
             b->timed_out ? "timeout" : atomic_load(&b->status) == FAILED ? "error" :
             atomic_load(&b->status) == FINISHED ? "eof" : "stopped");
    current = NULL;
    release(b);
}
