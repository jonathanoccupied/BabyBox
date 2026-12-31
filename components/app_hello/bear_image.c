// SPDX-License-Identifier: Apache-2.0
#include "bear_image.h"

#include <stdbool.h>
#include <stddef.h>
#include "esp_heap_caps.h"
#include "esp_jpeg_dec.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"
#include "freertos/semphr.h"

#define BEAR_ASSETS(X) \
    X(0) X(1) X(2) X(3) X(4) X(5) X(6) X(7) X(8) X(9) X(10) X(11) \
    X(12) X(13) X(14) X(15) X(16) X(17) X(18) X(19) X(20) X(21) X(22) X(23) \
    X(24) X(25) X(26) X(27) X(28) X(29) X(30) X(31) X(32) X(33) X(34) X(35) \
    X(36) X(37) X(38) X(39) X(40) X(41) X(42) X(43) X(44) X(45) X(46) X(47)
#define DECLARE(i) extern const uint8_t bear_##i[]; extern const uint32_t bear_##i##_length;
BEAR_ASSETS(DECLARE)
#define ASSET(i) [i] = {bear_##i, &bear_##i##_length},
static const struct { const uint8_t *data; const uint32_t *length; } assets[] = {
    BEAR_ASSETS(ASSET)
};
_Static_assert(sizeof assets / sizeof assets[0] == BEAR_COUNT, "Pose count mismatch");

enum {
    CACHE_SIZE = 6, FRAME_BYTES = BEAR_PIXELS * sizeof(uint16_t),
    STACK_BYTES = 12 * 1024, PRIORITY = 2, WAIT_MS = 2,
    PSRAM = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT, RESERVE = 4 * 1024 * 1024,
    DECODE_MARGIN = 64 * 1024,
    LISTEN_START = 8, LISTEN_END = 15, THINK_START = 18, THINK_END = 23,
    TRANSITION_START = 24, PATH_LENGTH = 8, LOOKAHEAD = 3,
};

static const unsigned endpoints[] = {0, LISTEN_START, THINK_START, 0};
_Static_assert(BEAR_COUNT == TRANSITION_START + 3 * PATH_LENGTH, "Unexpected transition count");

typedef struct {
    uint16_t *pixels;
    unsigned index, age;
} slot_t;

// One UI owner, one optional software decoder. Only slot metadata is locked.
// The displayed slot stays pinned even if the next request times out.
static struct {
    slot_t slots[CACHE_SIZE], *visible;
    unsigned count, requested, clock;
    bool reverse;
    SemaphoreHandle_t lock, done;
    TaskHandle_t worker;
    jpeg_dec_handle_t decoder;
} cache;

static bool decode(unsigned index, slot_t *slot)
{
    if (!cache.decoder) {
        jpeg_dec_config_t cfg = DEFAULT_JPEG_DEC_CONFIG();
        cfg.output_type = JPEG_PIXEL_FORMAT_RGB565_LE;
        jpeg_dec_handle_t decoder = NULL;
        if (jpeg_dec_open(&cfg, &decoder) != JPEG_ERR_OK || !decoder) return false;
        cache.decoder = decoder;
    }
    // esp_new_jpeg takes a mutable pointer but only reads the input bitstream.
    jpeg_dec_io_t io = {
        .inbuf = (uint8_t *)assets[index].data, .inbuf_len = (int)*assets[index].length,
        .outbuf = (uint8_t *)slot->pixels,
    };
    jpeg_dec_header_info_t info = {0};
    int bytes = 0;
    if (jpeg_dec_parse_header(cache.decoder, &io, &info) == JPEG_ERR_OK &&
        info.width == BEAR_SIDE && info.height == BEAR_SIDE &&
        jpeg_dec_get_outbuf_len(cache.decoder, &bytes) == JPEG_ERR_OK && bytes == FRAME_BYTES &&
        jpeg_dec_process(cache.decoder, &io) == JPEG_ERR_OK && io.out_size == FRAME_BYTES) {
        return true;
    }
    // A malformed asset must not prevent subsequent valid poses from loading.
    jpeg_dec_close(cache.decoder);
    cache.decoder = NULL;
    return false;
}

static slot_t *find(unsigned index)
{
    for (unsigned i = 0; i < cache.count; i++) {
        if (cache.slots[i].index == index) return &cache.slots[i];
    }
    return NULL;
}

static slot_t *replaceable(unsigned protected_slots)
{
    slot_t *victim = NULL;
    for (unsigned i = 0; i < cache.count; ++i) {
        slot_t *s = &cache.slots[i];
        if (s == cache.visible || (protected_slots & (1u << i))) continue;
        if (s->index == BEAR_COUNT) return s;
        if (!victim || s->age < victim->age) victim = s;
    }
    return victim;
}

// Follow requests, including ones whose pixels have not arrived yet.
// Entering the far end from a lower-numbered pose means playing backwards.
static bool moving_back(unsigned index, unsigned previous)
{
    if (index < TRANSITION_START) return previous < TRANSITION_START && previous > index;
    unsigned path = (index - TRANSITION_START) / PATH_LENGTH;
    unsigned first = TRANSITION_START + path * PATH_LENGTH;
    if (previous >= first && previous < first + PATH_LENGTH) return previous > index;
    if (index == first) return false;
    if (index == first + PATH_LENGTH - 1) return true;
    if (previous < TRANSITION_START) {
        unsigned pose = previous >= THINK_START ? THINK_START : previous >= LISTEN_START ? LISTEN_START : 0;
        if (pose == endpoints[path]) return false;
        if (pose == endpoints[path + 1]) return true;
    }
    return index - first >= PATH_LENGTH / 2;
}

static unsigned predict(unsigned index)
{
    if (index >= TRANSITION_START) {
        unsigned path = (index - TRANSITION_START) / PATH_LENGTH;
        unsigned offset = (index - TRANSITION_START) % PATH_LENGTH;
        if (cache.reverse) return offset ? index - 1 : endpoints[path];
        return offset == PATH_LENGTH - 1 ? endpoints[path + 1] : index + 1;
    }
    if (index == 6 || index == 7) return index == 6 ? 7 : 6;
    if (index > LISTEN_END && index < THINK_START) return index == 16 ? 17 : 16;
    if (index == 0 || index == LISTEN_START || index == THINK_START) return index + 1;
    if (index == 5 || index == LISTEN_END || index == THINK_END) return index - 1;
    return cache.reverse ? index - 1 : index + 1;
}

// Fill the first hole in the current trajectory. Protect all earlier hits,
// even after a reversal, so prefetch can never evict the pending request.
static slot_t *next_job(unsigned *index)
{
    unsigned keep = 0;
    *index = cache.requested;
    // Spoken syllables can jump by two shapes in a single tick. Warm that
    // trajectory first, then the other shapes, while still on the home page.
    // Only fill the entire set if it fits, otherwise keep the one-step policy.
    static const uint8_t mouth[] = {0, 2, 4, 5, 3, 1};
    if (*index < sizeof mouth && cache.count >= sizeof mouth) {
        slot_t *current = find(*index);
        if (!current) return replaceable(0);
        keep = 1u << (current - cache.slots);
        for (unsigned i = 0; i < sizeof mouth; ++i) {
            *index = mouth[i];
            slot_t *hit = find(*index);
            if (!hit) return replaceable(keep);
            keep |= 1u << (hit - cache.slots);
        }
        return NULL;
    }
    unsigned ahead = *index >= TRANSITION_START ? LOOKAHEAD : 1;
    for (unsigned step = 0; step <= ahead; ++step) {
        slot_t *hit = find(*index);
        if (!hit) return replaceable(keep);
        if (step && *index < TRANSITION_START) break;
        keep |= 1u << (hit - cache.slots);
        *index = predict(*index);
    }
    return NULL;
}

static bool prepare_one(void)
{
    unsigned index;
    xSemaphoreTake(cache.lock, portMAX_DELAY);
    slot_t *slot = next_job(&index);
    if (slot) slot->index = BEAR_COUNT;
    xSemaphoreGive(cache.lock);
    if (!slot) return false;
    bool ok = decode(index, slot);
    xSemaphoreTake(cache.lock, portMAX_DELAY);
    if (ok) {
        slot->index = index;
        slot->age = ++cache.clock;
    }
    if (index == cache.requested) xSemaphoreGive(cache.done);
    xSemaphoreGive(cache.lock);
    return ok;
}

static void worker(void *arg)
{
    (void)arg;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        // Recheck the latest request between every two software decodes.
        while (prepare_one()) {}
    }
}

static void initialize(void)
{
    while (cache.count < CACHE_SIZE &&
           heap_caps_get_free_size(PSRAM) >= RESERVE + STACK_BYTES + DECODE_MARGIN + FRAME_BYTES) {
        uint16_t *pixels = heap_caps_aligned_alloc(16, FRAME_BYTES, PSRAM);
        if (!pixels) break;
        cache.slots[cache.count++] = (slot_t){.pixels = pixels, .index = BEAR_COUNT};
    }
    if (cache.count < 2) return;
    cache.lock = xSemaphoreCreateMutex();
    cache.done = xSemaphoreCreateBinary();
    if (cache.lock && cache.done &&
        xTaskCreateWithCaps(worker, "bear_jpeg", STACK_BYTES, NULL, PRIORITY,
                            &cache.worker, PSRAM) == pdPASS) return;
    if (cache.done) vSemaphoreDelete(cache.done);
    if (cache.lock) vSemaphoreDelete(cache.lock);
    cache.worker = NULL;
}

static const uint16_t *show(slot_t *slot)
{
    if (!slot) return NULL;
    cache.visible = slot;
    slot->age = ++cache.clock;
    return slot->pixels;
}

static const uint16_t *direct(unsigned index)
{
    slot_t *slot = find(index);
    if (slot) return show(slot);
    // Task creation failed or there is only enough space for one static
    // pose. Never allow a failed decode to damage a borrowed canvas.
    slot = replaceable(0);
    if (!slot) return NULL;
    slot->index = BEAR_COUNT;
    if (!decode(index, slot)) return NULL;
    slot->index = index;
    return show(slot);
}

const uint16_t *bear_image(unsigned index)
{
    if (index >= BEAR_COUNT) return NULL;
    if (!cache.count || (cache.count == 1 && cache.visible && cache.visible->index != index)) {
        initialize();
    }
    if (!cache.count) return NULL;
    if (!cache.worker) return direct(index);

    xSemaphoreTake(cache.lock, portMAX_DELAY);
    if (index != cache.requested) cache.reverse = moving_back(index, cache.requested);
    cache.requested = index;
    slot_t *slot = find(index);
    if (!slot) {
        xSemaphoreTake(cache.done, 0); // discard a prior timed-out completion
        xSemaphoreGive(cache.lock);
        xTaskNotifyGive(cache.worker);
        xSemaphoreTake(cache.done, pdMS_TO_TICKS(WAIT_MS));
        xSemaphoreTake(cache.lock, portMAX_DELAY);
        slot = find(index);
    }
    const uint16_t *pixels = show(slot);
    xSemaphoreGive(cache.lock);
    if (pixels) xTaskNotifyGive(cache.worker);
    return pixels;
}
