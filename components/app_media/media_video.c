#include "media_video.h"
#include "app_media.h"

#include "esp_heap_caps.h"
#include "esp_log.h"
#include <string.h>
#include <pthread.h>

enum {
    PIXELS = APP_MEDIA_FRAME_SIDE * APP_MEDIA_FRAME_SIDE,
    FRAME_BYTES = PIXELS * sizeof(uint16_t),
    LEGACY_WIDTH = 320,
    LEGACY_HEIGHT = 240,
    CROP_X = (LEGACY_WIDTH - LEGACY_HEIGHT) / 2,
};

_Static_assert(APP_MEDIA_FRAME_SIDE == 2 * LEGACY_HEIGHT, "Legacy video scales by two");

uint16_t *app_media_alloc_frame(void)
{
    // Same alignment, size and PSRAM encryption domain for every slot. The
    // IDF allocator aligns both the base and allocation to DMA/cache lines.
    const jpeg_decode_memory_alloc_cfg_t output = {.buffer_direction = JPEG_DEC_ALLOC_OUTPUT_BUFFER};
    size_t capacity = 0;
    uint16_t *pixels = jpeg_alloc_decoder_mem(FRAME_BYTES, &output, &capacity);
    if (capacity >= FRAME_BYTES) return pixels;
    heap_caps_free(pixels);
    return NULL;
}

static esp_err_t video_open(media_video_t *video)
{
    const jpeg_decode_memory_alloc_cfg_t input = {.buffer_direction = JPEG_DEC_ALLOC_INPUT_BUFFER};
    const jpeg_decode_engine_cfg_t engine = {.intr_priority = 1, .timeout_ms = 100};
    size_t capacity = 0;
    media_video_t fresh = {0};
    fresh.input = jpeg_alloc_decoder_mem(MAX_JPEG, &input, &capacity);
    fresh.pixels = app_media_alloc_frame();
    fresh.capacity = FRAME_BYTES;
    esp_err_t result = ESP_ERR_NO_MEM;
    if (fresh.input && fresh.pixels && capacity >= MAX_JPEG) {
        result = jpeg_new_decoder_engine(&engine, &fresh.engine);
    }
    if (result != ESP_OK) {
        heap_caps_free(fresh.input);
        heap_caps_free(fresh.pixels);
        return result;
    }
    *video = fresh;
    return ESP_OK;
}

static void expand_legacy(uint16_t *pixels)
{
    // Expand bottom-up in the same DMA buffer. Write the lower duplicate first
    // so even the overlapping first source row is intact until fully consumed.
    for (int y = LEGACY_HEIGHT - 1; y >= 0; --y) {
        const uint16_t *src = pixels + y * LEGACY_WIDTH + CROP_X;
        uint16_t *lower = pixels + (2 * y + 1) * APP_MEDIA_FRAME_SIDE;
        for (int x = 0; x < LEGACY_HEIGHT; x++) {
            uint16_t pixel = __builtin_bswap16(src[x]);
            lower[2 * x] = pixel;
            lower[2 * x + 1] = pixel;
        }
        memcpy(lower - APP_MEDIA_FRAME_SIDE, lower, APP_MEDIA_FRAME_SIDE * sizeof(*lower));
    }
}

// The driver shares interrupt registration between decoder handles. Keep
// create/process/destroy in one ownership domain, including preview cleanup.
static pthread_mutex_t decoder_lock=PTHREAD_MUTEX_INITIALIZER;

static esp_err_t decode(media_video_t *video, const media_frame_t *frame)
{
    if (frame->size < 4 || frame->size > MAX_JPEG) return ESP_ERR_INVALID_SIZE;
    if (!video->engine) {
        const esp_err_t err = video_open(video);
        if (err != ESP_OK) return err;
    }
    const jpeg_decode_cfg_t config = {
        .output_format = JPEG_DECODE_OUT_FORMAT_RGB565,
        .rgb_order = JPEG_DEC_RGB_ELEMENT_ORDER_RGB,
        .conv_std = JPEG_YUV_RGB_CONV_STD_BT601,
    };
    // Compressed frames may begin at odd addresses in mapped flash, outside DMA memory.
    memcpy(video->input, frame->jpeg, frame->size);
    jpeg_decode_picture_info_t info = {0};
    esp_err_t err = jpeg_decoder_get_info(video->input, frame->size, &info);
    if (err != ESP_OK) return err;
    const bool legacy = info.width == LEGACY_WIDTH && info.height == LEGACY_HEIGHT;
    if (!legacy && (info.width != APP_MEDIA_FRAME_SIDE || info.height != APP_MEDIA_FRAME_SIDE)) {
        return ESP_ERR_INVALID_SIZE;
    }
    if (info.sample_method != JPEG_DOWN_SAMPLING_YUV420 &&
        info.sample_method != JPEG_DOWN_SAMPLING_YUV422 &&
        info.sample_method != JPEG_DOWN_SAMPLING_YUV444) return ESP_ERR_NOT_SUPPORTED;

    uint32_t produced = 0;
    err = jpeg_decoder_process(video->engine, &config, video->input, frame->size,
                               (uint8_t *)video->pixels, video->capacity, &produced);
    if (err != ESP_OK) return err;
    const size_t expected = legacy ? LEGACY_WIDTH * LEGACY_HEIGHT * sizeof(uint16_t) : FRAME_BYTES;
    if (produced != expected) return ESP_ERR_INVALID_SIZE;
    // S31 JPEG RGB output is in LCD wire order. GSP expects native RGB565.
    if (legacy) {
        expand_legacy(video->pixels);
    } else {
        // DMA output is word-aligned. Swap both RGB565 pixels per load/store.
        typedef uint32_t __attribute__((__may_alias__)) pixel_pair_t;
        pixel_pair_t *pairs = (pixel_pair_t *)video->pixels;
        for (size_t i = 0; i < PIXELS / 2; i++) {
            const uint32_t pair = pairs[i];
            pairs[i] = ((pair & 0x00ff00ffu) << 8) | ((pair >> 8) & 0x00ff00ffu);
        }
    }
    return ESP_OK;
}

esp_err_t media_video_decode(media_video_t *video, const media_frame_t *frame)
{
    if (pthread_mutex_lock(&decoder_lock)!=0) return ESP_FAIL;
    const esp_err_t result=decode(video,frame);
    return pthread_mutex_unlock(&decoder_lock)==0 ? result : ESP_FAIL;
}

static bool picture(const uint8_t *data, size_t length, uint16_t *output, bool full)
{
    _Static_assert(APP_THUMB_PACKET == MAX_JPEG + FRAME_PREFIX, "Packet bound");
    media_frame_t frame;
    if (!output || !split_frame(data, length, &frame)) return false;
    if (pthread_mutex_trylock(&decoder_lock)!=0) return false;
    media_video_t decoder = {0};
    bool ok = decode(&decoder, &frame) == ESP_OK;
    if (decoder.engine && jpeg_del_decoder_engine(decoder.engine) != ESP_OK) ok = false;
    if (pthread_mutex_unlock(&decoder_lock)!=0) ok = false;
    if (ok && full) {
        memcpy(output, decoder.pixels, FRAME_BYTES);
    } else if (ok) {
        // Sample pixel centers across the entire square. Constant divisors
        // let the compiler strength-reduce both mappings for the S31.
        _Static_assert(APP_THUMB_WIDTH == APP_THUMB_HEIGHT, "square tile");
        for (unsigned y = 0; y < APP_THUMB_HEIGHT; ++y) {
            unsigned row = (2*y+1)*APP_MEDIA_FRAME_SIDE/(2*APP_THUMB_HEIGHT);
            const uint16_t *src = decoder.pixels + row * APP_MEDIA_FRAME_SIDE;
            for (unsigned x = 0; x < APP_THUMB_WIDTH; ++x)
                output[y * APP_THUMB_WIDTH + x] = src[(2*x+1)*APP_MEDIA_FRAME_SIDE/(2*APP_THUMB_WIDTH)];
        }
    }
    heap_caps_free(decoder.input);
    heap_caps_free(decoder.pixels);
    return ok;
}

bool app_media_thumbnail(const uint8_t *data, size_t length, uint16_t *output)
{
    return picture(data, length, output, false);
}

bool app_media_photo(const uint8_t *data, size_t length, uint16_t *output)
{
    return picture(data, length, output, true);
}
