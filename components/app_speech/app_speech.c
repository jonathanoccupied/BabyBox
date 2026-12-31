// SPDX-License-Identifier: Apache-2.0
#include "app_speech.h"

#include <stdbool.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include "bsp/esp_mosaico.h"
#include "esp_codec_dev.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "speech_models.h"
#include "speech_cloud.h"
#include "speech_echo.h"

#define TAG "babybox_mic"

enum {
    MODE_MASK = 3,
    GENERATION = MODE_MASK + 1,
    CAPTURE_STACK_BYTES = 12 * 1024,
    CAPTURE_PRIORITY = 4,
    READ_RETRY_MS = 50,
    WAKE_HOLDOFF = SPEECH_RATE / 2,
};

typedef struct {
    esp_codec_dev_handle_t mic;
    void (*event)(int, unsigned, unsigned);
    void (*pcm)(const int16_t *, size_t);
    speech_models_t *models;
    speech_cloud_t *cloud;
    int local;
    unsigned route;
    bool read_error;
    bool online_without_worker;
    speech_echo_t echo;
    unsigned wake_gate;
    size_t wake_used, holdoff, wake_flush;
    _Alignas(16) int16_t wake[SPEECH_CAPACITY];
    _Alignas(16) int16_t input[SPEECH_CAPACITY];
} speech_t;

/* The board owns one ES8311. The requested route is shared across tasks.
 * Generation protects against a rapid mode A -> B -> A during a blocking read. */
static atomic_uint requested;
static atomic_bool claimed;

bool app_speech_thinking(void)
{
    return app_speech_route_thinking(atomic_load(&requested));
}

bool app_speech_route_thinking(unsigned route)
{
    return (route & MODE_MASK) == APP_SPEECH_COMMAND && speech_cloud_pending(route);
}

// Set once by the startup task before launching the capture task.
static struct {
    speech_connected_t connected;
    speech_recognize_t recognize;
    speech_partial_t partial;
} hooks;

void app_speech_set_cloud(speech_connected_t connected, speech_recognize_t recognize)
{
    if (atomic_load(&claimed)) {
        ESP_LOGW(TAG, "Register speech provider before startup");
        return;
    }
    hooks.connected = connected;
    hooks.recognize = recognize;
}

void app_speech_set_partial(speech_partial_t partial)
{
    if (atomic_load(&claimed)) {
        ESP_LOGW(TAG, "Register speech preview before startup");
        return;
    }
    hooks.partial = partial;
}

static unsigned next_route(unsigned current, unsigned mode)
{
    return ((current & ~(unsigned)MODE_MASK) + GENERATION) | mode;
}

unsigned app_speech_set_mode(int mode)
{
    if (mode < APP_SPEECH_PASSIVE || mode > APP_SPEECH_RECORDING) {
        ESP_LOGW(TAG, "Invalid audio route %d", mode);
        return atomic_load(&requested);
    }
    unsigned old = atomic_load(&requested);
    for (;;) {
        unsigned next = next_route(old, (unsigned)mode);
        if (atomic_compare_exchange_weak(&requested, &old, next)) {
            return next;
        }
    }
}

static void publish(speech_t *context, unsigned route, int event, unsigned clip)
{
    if (!event) return;
    unsigned next = next_route(route, APP_SPEECH_PASSIVE);
    if (!atomic_compare_exchange_strong(&requested, &route, next)) return;
    ESP_LOGI(TAG, "Speech event %d", event);
    context->event(event, route, clip);
}

// WakeNet has its own contiguous stream. Its chunk size can differ from both
// MultiNet and the 20 ms recorder. Never join frames across a permission change.
static bool wake_detected(speech_t *context, size_t count)
{
    if (!context->models || !(context->wake_gate & 1u) ||
        context->wake_gate != speech_wake_gate()) return false;
    const size_t frame = speech_models_samples(context->models, APP_SPEECH_PASSIVE);
    bool wake = false;
    for (size_t offset = 0; offset < count;) {
        size_t n = frame - context->wake_used;
        if (n > count - offset) n = count - offset;
        memcpy(context->wake + context->wake_used, context->input + offset, n * sizeof(int16_t));
        context->wake_used += n;
        offset += n;
        if (context->wake_used < frame) continue;
        context->wake_used = 0;
        if (context->wake_flush) {
            // S31 WakeNet9 cannot safely call clean(). Advance it with silence
            // while the six 240-sample I2S receive buffers drain.
            memset(context->wake, 0, frame * sizeof(int16_t));
            (void)speech_models_detect(context->models, APP_SPEECH_PASSIVE, context->wake);
            context->wake_flush = context->wake_flush > frame ? context->wake_flush - frame : 0;
            continue;
        }
        speech_echo_filter(&context->echo, context->wake, frame);
        int event = speech_models_detect(context->models, APP_SPEECH_PASSIVE, context->wake);
        if (context->holdoff) {
            context->holdoff = context->holdoff > frame ? context->holdoff - frame : 0;
        } else if (event == APP_SPEECH_WAKE) {
            wake = true;
            context->holdoff = WAKE_HOLDOFF;
        }
    }
    return wake && context->wake_gate == speech_wake_gate();
}

static void process_input(speech_t *context, int mode, unsigned route, size_t count)
{
    if (mode == APP_SPEECH_RECORDING && route == atomic_load(&requested)) {
        context->pcm(context->input, count);
    }
    if (wake_detected(context, count)) {
        speech_cloud_cancel(context->cloud);
        publish(context, route, APP_SPEECH_WAKE, 0);
    } else if (mode == APP_SPEECH_COMMAND && route == atomic_load(&requested)) {
        speech_cloud_feed(context->cloud, context->input, count);
        if (!context->local) {
            context->local = speech_models_detect(context->models, mode, context->input);
            if (context->online_without_worker && context->local == APP_SPEECH_RECORD) {
                context->local = APP_SPEECH_TIMEOUT;
            }
        }
        unsigned clip = 0;
        int event = speech_cloud_result(context->cloud, context->local, &clip);
        publish(context, route, event, clip);
    }
}

static void capture_step(speech_t *context)
{
    const unsigned gate = speech_wake_gate();
    if (gate != context->wake_gate) {
        context->wake_used = 0;
        context->holdoff = 0;
        context->wake_flush = gate & 1u && gate != 1u ? 6u * 240u : 0;
        context->wake_gate = gate;
    }
    unsigned route = atomic_load(&requested);
    int mode = route & MODE_MASK;
    if (route != context->route) {
        context->route = route;
        context->local = 0;
        // speech_cloud_begin normally snapshots connectivity for this turn.
        // Keep the same guard if startup failed before allocating the worker.
        context->online_without_worker = !context->cloud && mode == APP_SPEECH_COMMAND &&
                                         hooks.connected && hooks.connected();
        speech_cloud_begin(context->cloud, route, mode == APP_SPEECH_COMMAND);
        speech_models_reset(context->models, mode);
    }
    size_t count = speech_models_samples(context->models, mode);
    int bytes = (int)(count * sizeof(context->input[0]));
    int status = esp_codec_dev_read(context->mic, context->input, bytes);
    if (status != ESP_CODEC_DEV_OK) {
        if (!context->read_error) {
            ESP_LOGE(TAG, "Mic read error %d", status);
        }
        context->read_error = true;
        if (mode == APP_SPEECH_COMMAND) {
            int event = speech_cloud_heard(context->cloud) ? APP_SPEECH_UNHEARD : APP_SPEECH_TIMEOUT;
            speech_cloud_cancel(context->cloud);
            publish(context, route, event, 0);
        }
        vTaskDelay(pdMS_TO_TICKS(READ_RETRY_MS));
        return;
    }
    context->read_error = false;
    process_input(context, mode, route, count);
    if (mode == APP_SPEECH_COMMAND && route != atomic_load(&requested)) {
        speech_cloud_cancel(context->cloud);
    }
}

static void capture_task(void *arg)
{
    speech_t *context = arg;
    context->models = speech_models_open();
    if (!context->models) {
        ESP_LOGW(TAG, "No recognizer, recording remains available");
    }
    context->cloud = speech_cloud_open(hooks.connected, hooks.recognize, &requested, hooks.partial);
    if (hooks.recognize && !context->cloud) {
        ESP_LOGW(TAG, "Online worker unavailable, keeping local commands");
    }
    for (;;) {
        capture_step(context);
    }
}

static esp_err_t open_capture(speech_t *context)
{
    context->mic = bsp_audio_codec_microphone_init();
    if (!context->mic) {
        return ESP_ERR_NOT_FOUND;
    }
    esp_codec_dev_sample_info_t format = {
        .sample_rate = SPEECH_RATE, .bits_per_sample = 16, .channel = 1,
    };
    int status = esp_codec_dev_open(context->mic, &format);
    if (status != ESP_CODEC_DEV_OK) {
        return status;
    }
    if (esp_codec_dev_set_in_gain(context->mic, 30.0f) != ESP_CODEC_DEV_OK) {
        ESP_LOGW(TAG, "Using default microphone gain");
    }
    if (xTaskCreatePinnedToCore(capture_task, "voice_input", CAPTURE_STACK_BYTES,
                                context, CAPTURE_PRIORITY, NULL, 1) != pdPASS) {
        if (esp_codec_dev_close(context->mic) != ESP_CODEC_DEV_OK) {
            ESP_LOGE(TAG, "Cannot close microphone after task creation failure");
        }
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

esp_err_t app_speech_start(void (*on_event)(int, unsigned, unsigned), void (*on_pcm)(const int16_t *, size_t))
{
    if (!on_event || !on_pcm) {
        return ESP_ERR_INVALID_ARG;
    }
    if (atomic_exchange(&claimed, true)) {
        return ESP_ERR_INVALID_STATE;
    }
    speech_t *context = heap_caps_aligned_calloc(_Alignof(speech_t), 1, sizeof(*context), MALLOC_CAP_8BIT);
    if (!context) {
        atomic_store(&claimed, false);
        return ESP_ERR_NO_MEM;
    }
    context->event = on_event;
    context->pcm = on_pcm;
    esp_err_t status = open_capture(context);
    if (status != ESP_OK) {
        free(context);
        atomic_store(&claimed, false);
    }
    return status;
}
