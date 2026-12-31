#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    SAMPLE_RATE = 16000,
    MAX_SAMPLES = 20 * SAMPLE_RATE,
    FRAME_AUDIO = SAMPLE_RATE / 10 * sizeof(int16_t),
    FRAME_AUDIO_20 = SAMPLE_RATE / 20 * sizeof(int16_t),
    // Largest possible prefix, used to size the shared stream buffer.
    FRAME_PREFIX = 4 + FRAME_AUDIO,
    MAX_JPEG = 196608,
};

typedef struct {
    const uint8_t *pcm;
    const uint8_t *jpeg;
    uint32_t size;
    uint32_t pcm_size;
} media_frame_t;

typedef struct {
    uint8_t *bytes;
    size_t used;
    size_t last_voice;
    size_t voiced;
    size_t minimum_voice_at;
    uint32_t energy;
    bool finished;
} capture_t;

uint32_t media_jpeg_size(const uint8_t header[4]);
uint32_t media_audio_size(const uint8_t header[4]);
bool split_frame(const uint8_t *data, size_t length, media_frame_t *frame);
bool capture_feed(capture_t *cap, const int16_t *samples, size_t count);
size_t capture_size(const capture_t *cap);
size_t capture_size_before_wake(const capture_t *cap);
int16_t decode_voice(uint8_t code);
