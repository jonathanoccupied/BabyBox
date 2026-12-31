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
    WAKE_TAIL = SPEECH_RATE, // Keep quiet syllables and trailing silence.
    WAKE_FLOOR = 45,
    WAKE_PRIME = SPEECH_RATE / 2,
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
    size_t wake_used, holdoff, wake_flush, wake_tail, primed;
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

// Skip passive inference in a quiet room. Check variation rather than DC
// offset. Commands always process the full stream, including silence.
static bool wake_audio(speech_t *context, size_t count)
{
    int32_t sum = 0;
    for (size_t i=0; i<count; ++i) sum += context->wake[i];
    int32_t mean = sum / (int32_t)count;
    unsigned level = 0;
    for (size_t i=0; i<count; ++i) level += abs(context->wake[i] - mean);
    if (level >= WAKE_FLOOR * count) context->wake_tail = WAKE_TAIL;
    if (!context->wake_tail) {
        // Supply the decoder's initial quiet context at the microphone rate.
        // Do this only once after a reset. Do not publish from quiet frames.
        if (context->primed < WAKE_PRIME) {
            speech_models_detect(context->models, APP_SPEECH_PASSIVE, context->wake);
            context->primed += count;
        }
        return false;
    }
    if (context->wake_tail <= count) {
        context->wake_tail = 0;
        context->primed = 0;
        speech_models_reset(context->models);
        return false;
    }
    context->wake_tail -= count;
    return true;
}

static bool local_frame(speech_t *context, int mode, size_t frame, bool allowed)
{
    const bool command = mode == APP_SPEECH_COMMAND && !context->local;
    const bool guard = context->holdoff != 0;
    if (guard) context->holdoff = context->holdoff > frame ? context->holdoff - frame : 0;
    if (context->wake_flush) {
        // Drain six 240-sample DMA buffers after returning to the home screen.
        context->wake_flush = context->wake_flush > frame ? context->wake_flush - frame : 0;
        if (!command) return false;
        allowed = false;
    }
    if (allowed) speech_echo_filter(&context->echo, context->wake, frame);
    if (!command && (!allowed || !wake_audio(context, frame))) return false;
    int event = speech_models_detect(context->models, command ? APP_SPEECH_COMMAND : APP_SPEECH_PASSIVE,
                                     context->wake);
    if (event == APP_SPEECH_WAKE) {
        if (!allowed || guard || context->wake_gate != speech_wake_gate()) return false;
        context->holdoff = WAKE_HOLDOFF;
        return true;
    }
    if (command) {
        context->local = context->online_without_worker && event == APP_SPEECH_RECORD
                         ? APP_SPEECH_TIMEOUT : event;
    }
    return false;
}

// Recorder blocks can differ in size from the shared MultiNet frame. Only
// the private input copy is echo filtered. Never modify recordings or ASR.
static bool wake_detected(speech_t *context, int mode, size_t count)
{
    bool allowed = (context->wake_gate & 1u) && context->wake_gate == speech_wake_gate();
    if (!context->models) {
        if (mode == APP_SPEECH_COMMAND) context->local = APP_SPEECH_TIMEOUT;
        return false;
    }
    if (!allowed && (mode != APP_SPEECH_COMMAND || context->local)) return false;
    const size_t frame = speech_models_samples(context->models, APP_SPEECH_PASSIVE);
    for (size_t offset = 0; offset < count;) {
        size_t n = frame - context->wake_used;
        if (n > count - offset) n = count - offset;
        memcpy(context->wake + context->wake_used, context->input + offset, n * sizeof(int16_t));
        context->wake_used += n;
        offset += n;
        if (context->wake_used < frame) continue;
        context->wake_used = 0;
        if (local_frame(context, mode, frame, allowed)) return true;
    }
    return false;
}

static void process_input(speech_t *context, int mode, unsigned route, size_t count)
{
    if (mode == APP_SPEECH_RECORDING && route == atomic_load(&requested)) {
        context->pcm(context->input, count);
    }
    if (route != atomic_load(&requested)) return;
    if (wake_detected(context, mode, count)) {
        speech_cloud_cancel(context->cloud);
        publish(context, route, APP_SPEECH_WAKE, 0);
    } else if (mode == APP_SPEECH_COMMAND && route == atomic_load(&requested)) {
        speech_cloud_feed(context->cloud, context->input, count);
        unsigned clip = 0;
        int event = speech_cloud_result(context->cloud, context->local, &clip);
        publish(context, route, event, clip);
    }
}

static void reset_input(speech_t *context)
{
    context->wake_used = 0;
    context->primed = 0;
    context->wake_tail = 0;
    speech_models_reset(context->models);
}

static void capture_step(speech_t *context)
{
    const unsigned gate = speech_wake_gate();
    unsigned route = atomic_load(&requested);
    if (gate != context->wake_gate || route != context->route) {
        reset_input(context);
    }
    if (gate != context->wake_gate) {
        context->holdoff = 0;
        context->wake_flush = gate & 1u && gate != 1u ? 6u * 240u : 0;
        context->wake_gate = gate;
    }
    int mode = route & MODE_MASK;
    if (route != context->route) {
        context->route = route;
        context->local = 0;
        // speech_cloud_begin normally snapshots connectivity for this turn.
        // Keep the same guard if startup failed before allocating the worker.
        context->online_without_worker = !context->cloud && mode == APP_SPEECH_COMMAND &&
                                         hooks.connected && hooks.connected();
        speech_cloud_begin(context->cloud, route, mode == APP_SPEECH_COMMAND);
    }
    size_t count = speech_models_samples(context->models, mode);
    int bytes = (int)(count * sizeof(context->input[0]));
    int status = esp_codec_dev_read(context->mic, context->input, bytes);
    if (status != ESP_CODEC_DEV_OK) {
        if (!context->read_error) {
            reset_input(context);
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
