#include "media_core.h"

enum {
    FLAG_20_FPS = 0x80, // bit 31 of the little-endian length word
    ULAW_BIAS = 132,
    ULAW_LIMIT = 32635,
    WINDOW = SAMPLE_RATE / 100,
    VOICE_LEVEL = 280,
    MIN_VOICE = SAMPLE_RATE * 12 / 100,
    AUTO_STOP = SAMPLE_RATE * 17 / 10,
    VOICE_TAIL = SAMPLE_RATE / 4,
};

uint32_t media_jpeg_size(const uint8_t data[4])
{
    const uint32_t size = data[0] | ((uint32_t)data[1] << 8) |
                          ((uint32_t)data[2] << 16) | ((uint32_t)(data[3] & ~FLAG_20_FPS) << 24);
    return size >= 4 && size <= MAX_JPEG ? size : 0;
}

uint32_t media_audio_size(const uint8_t data[4])
{
    return data[3] & FLAG_20_FPS ? FRAME_AUDIO_20 : FRAME_AUDIO;
}

bool split_frame(const uint8_t *data, size_t length, media_frame_t *frame)
{
    if (!data || length < sizeof(uint32_t)) return false;
    const uint32_t size = media_jpeg_size(data);
    const uint32_t audio = media_audio_size(data);
    const size_t prefix = sizeof(uint32_t) + audio;
    if (!size || length < prefix + size) return false;
    const uint8_t *jpeg = data + prefix;
    if (jpeg[0] != 0xff || jpeg[1] != 0xd8 || jpeg[size - 2] != 0xff || jpeg[size - 1] != 0xd9) {
        return false;
    }
    *frame = (media_frame_t){.pcm = data + 4, .jpeg = jpeg, .size = size, .pcm_size = audio};
    return true;
}

static uint8_t encode_voice(int sample)
{
    const int magnitude = sample < 0 ? -sample : sample;
    const int biased = (magnitude > ULAW_LIMIT ? ULAW_LIMIT : magnitude) + ULAW_BIAS;
    const int exponent = 24 - __builtin_clz((unsigned)biased);
    const int mantissa = (biased >> (exponent + 3)) & 15;
    return (uint8_t)((sample < 0 ? 0x7f : 0xff) ^ (exponent << 4) ^ mantissa);
}

int16_t decode_voice(uint8_t code)
{
    const unsigned value = code ^ 0xff;
    const int magnitude = (((value & 15) * 8 + ULAW_BIAS) << ((value >> 4) & 7)) - ULAW_BIAS;
    return (int16_t)((value & 0x80) ? -magnitude : magnitude);
}

bool capture_feed(capture_t *cap, const int16_t *samples, size_t count)
{
    if (cap->finished) return false;
    for (size_t i = 0; i < count && cap->used < MAX_SAMPLES; ++i) {
        const int sample = samples[i];
        cap->bytes[cap->used++] = encode_voice(sample);
        cap->energy += sample < 0 ? -sample : sample;
        if (cap->used % WINDOW) continue;
        if (cap->energy >= VOICE_LEVEL * WINDOW) {
            cap->voiced += WINDOW;
            cap->last_voice = cap->used;
            if (!cap->minimum_voice_at && cap->voiced >= MIN_VOICE) {
                cap->minimum_voice_at = cap->used;
            }
        }
        cap->energy = 0;
        if (cap->voiced >= MIN_VOICE && cap->used - cap->last_voice >= AUTO_STOP) {
            cap->finished = true;
            return true;
        }
    }
    cap->finished = cap->used == MAX_SAMPLES;
    return cap->finished;
}

size_t capture_size(const capture_t *cap)
{
    if (cap->voiced < MIN_VOICE) return 0;
    const size_t end = cap->last_voice + VOICE_TAIL;
    return end < cap->used ? end : cap->used;
}

size_t capture_size_before_wake(const capture_t *cap)
{
    // Use the threshold measured on the original PCM. A wake word alone
    // must not qualify an otherwise silent or too-short message for storage.
    if (!cap->minimum_voice_at || cap->used < cap->minimum_voice_at + SAMPLE_RATE) return 0;
    const size_t before_wake = cap->used - SAMPLE_RATE;
    const size_t trimmed = capture_size(cap);
    return before_wake < trimmed ? before_wake : trimmed;
}
