// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "asr_result.h"

// Set before the sole recognition worker starts. Called only by that worker.
// Returning false aborts this request, without retrying a submitted POST.
void volc_on_turn_active(bool (*active)(void));

// until_us is the shared absolute turn deadline in esp_timer_get_time() units.
// Blocking calls for the speech worker. Inputs are borrowed for the duration of each call.
// 1..80000 mono 16 kHz signed little-endian samples. Failure clears the UTF-8 text buffer.
asr_result_t volc_asr_result(int64_t until_us, const char *speech_key, const int16_t *pcm,
                             size_t count, char *text, size_t capacity);
bool volc_asr(int64_t until_us, const char *speech_key, const int16_t *pcm, size_t count, char *text, size_t capacity);

// The speech worker sets pcm once and appends decoded samples before each
// progress callback. The prefix is stable. Return false from progress to
// cancel. Always wipe and free output->pcm after all readers stop, even
// when the stream fails. Only a true return authorizes complete replay.
typedef struct {
    uint8_t *pcm;
    size_t bytes;
    bool (*progress)(void *context);
    void *context;
} volc_output_t;
bool volc_tts_stream(int64_t until_us, const char *speech_key, const char *text, volc_output_t *output);

// 1..1200 UTF-8 bytes. Returns up to 20 seconds of raw 16 kHz mono signed s16le or NULL.
// Caller owns both return buffers and must clear private data and free() after use.
uint8_t *volc_tts(int64_t until_us, const char *speech_key, const char *text, size_t *pcm_bytes);

// Raw non-streaming chat JSON. Request and NUL-terminated response limited to 32 KiB each.
char *volc_chat(int64_t until_us, const char *ark_key, const char *request_json);
