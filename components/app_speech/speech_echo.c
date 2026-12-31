// SPDX-License-Identifier: Apache-2.0
#include "speech_echo.h"

#include <math.h>
#include <stdatomic.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

enum { LEVEL_FLOOR = 45, LEVEL_KNEE = 1600, LEVEL_RELEASE = 25, HOLD_MS = 35, FADE_MS = 75 };

static atomic_uint wake_gate = 1;

void app_speech_allow_wake(bool enabled)
{
    unsigned gate = atomic_load(&wake_gate);
    while ((gate & 1u) != (unsigned)enabled) {
        if (atomic_compare_exchange_weak(&wake_gate, &gate, gate + 1u)) break;
    }
}

unsigned speech_wake_gate(void)
{
    return atomic_load(&wake_gate);
}

// One speaker writer, one render reader. The meter never takes the echo lock.
static struct {
    atomic_uint tick;
    atomic_uint level;
    atomic_uint silence;
} meter;

enum { SPEAKER_BLOCK = SPEECH_RATE / 40, SILENT_TAIL = 4 * SPEAKER_BLOCK };

bool speech_echo_drained(void)
{
    unsigned silence = atomic_exchange(&meter.silence, 0);
    TickType_t age = xTaskGetTickCount() - atomic_load(&meter.tick);
    return silence >= SILENT_TAIL && age <= pdMS_TO_TICKS(100);
}

unsigned app_speech_voice_level(void)
{
    unsigned level = atomic_load(&meter.level);
    TickType_t tick = atomic_load(&meter.tick);
    TickType_t age = xTaskGetTickCount() - tick;
    if (age <= pdMS_TO_TICKS(HOLD_MS)) return level;
    // Pause, stop and read errors can end playback without a silence tail.
    const TickType_t end = pdMS_TO_TICKS(HOLD_MS + FADE_MS);
    if (age >= end) return 0;
    return level * (end - age) / (end - pdMS_TO_TICKS(HOLD_MS));
}

static void update_meter(const int16_t *samples, size_t count)
{
    uint64_t energy = 0;
    for (size_t i = 0; i < count; ++i) {
        int32_t sample = samples[i];
        energy += (uint32_t)(sample * sample);
    }
    unsigned silence = energy || count != SPEAKER_BLOCK ? 0 :
                       atomic_load(&meter.silence) + (unsigned)count;
    atomic_store(&meter.silence, silence > SILENT_TAIL ? SILENT_TAIL : silence);
    unsigned rms = (unsigned)sqrtf((float)energy / (float)count);
    unsigned amplitude = rms > LEVEL_FLOOR ? rms - LEVEL_FLOOR : 0;
    // Compress the range so quiet syllables remain visible. Follow attacks
    // immediately and let four 25 ms silence blocks close a fully open mouth.
    unsigned level = 125 * amplitude / (amplitude + LEVEL_KNEE);
    unsigned previous = app_speech_voice_level();
    if (previous > level + LEVEL_RELEASE) level = previous - LEVEL_RELEASE;
    atomic_store(&meter.tick, xTaskGetTickCount());
    atomic_store(&meter.level, level > 100 ? 100 : level);
}

// Single speaker and single microphone task. Both sides skip a contended frame
// rather than block I2S. Only the short history copy holds the flag.
static atomic_flag busy = ATOMIC_FLAG_INIT;
static struct {
    unsigned sequence, gate;
    size_t end, used;
    int16_t pcm[REFERENCE_SAMPLES];
} speaker;

void app_speech_playback(const int16_t *samples, size_t count)
{
    if (!samples || !count) return;
    if (count > REFERENCE_SAMPLES) {
        samples += count - REFERENCE_SAMPLES;
        count = REFERENCE_SAMPLES;
    }
    update_meter(samples, count);
    const unsigned gate = speech_wake_gate();
    if (!(gate & 1u) || atomic_flag_test_and_set(&busy)) return;
    if (speaker.gate != gate) {
        speaker.gate = gate;
        speaker.used = 0;
    }
    size_t first = REFERENCE_SAMPLES - speaker.end;
    if (first > count) first = count;
    memcpy(speaker.pcm + speaker.end, samples, first * sizeof(*samples));
    memcpy(speaker.pcm, samples + first, (count - first) * sizeof(*samples));
    speaker.end = (speaker.end + count) % REFERENCE_SAMPLES;
    speaker.used += count;
    if (speaker.used > REFERENCE_SAMPLES) speaker.used = REFERENCE_SAMPLES;
    speaker.sequence++;
    atomic_flag_clear(&busy);
}

static size_t snapshot(speech_echo_t *echo, size_t count)
{
    if (atomic_flag_test_and_set(&busy)) return 0;
    if (echo->sequence != speaker.sequence) {
        echo->sequence = speaker.sequence;
        echo->stale = 0;
    } else if (echo->stale < REFERENCE_SAMPLES) {
        echo->stale += count;
    }
    if (echo->stale >= REFERENCE_SAMPLES) speaker.used = 0;
    size_t used = speaker.gate == speech_wake_gate() ? speaker.used : 0;
    size_t start = (speaker.end + REFERENCE_SAMPLES - used) % REFERENCE_SAMPLES;
    size_t first = REFERENCE_SAMPLES - start;
    if (first > used) first = used;
    memcpy(echo->samples, speaker.pcm + start, first * sizeof(int16_t));
    memcpy(echo->samples + first, speaker.pcm, (used - first) * sizeof(int16_t));
    atomic_flag_clear(&busy);
    return used;
}

// Find the I2S delay without assuming aligned TX/RX blocks. Score every delay
// on a sparse subset first, then confirm the best lag with all samples.
static const int16_t *match(const int16_t *mic, size_t count, const int16_t *ref, size_t used)
{
    enum { STEP = 8 };
    const int16_t *best = NULL;
    float highest = 0;
    for (size_t offset=0; offset+count<=used; ++offset) {
        int32_t dot=0, power=0;
        for (size_t i=0; i<count; i+=STEP) {
            int x = ref[offset+i] >> 5;
            dot += x * (mic[i] >> 5);
            power += x*x;
        }
        float score = (float)dot * dot / (power + 1);
        if (score > highest) {
            highest = score;
            best = ref + offset;
        }
    }
    return best;
}

void speech_echo_filter(speech_echo_t *echo, int16_t *mic, size_t count)
{
    size_t used = snapshot(echo, count);
    if (used < count || !count) return;
    const int16_t *ref = match(mic, count, echo->samples, used);
    if (!ref) return;
    int64_t dot=0, output=0, input=0;
    for (size_t i=0; i<count; i++) {
        int x=ref[i], y=mic[i];
        dot += x*y;
        output += x*x;
        input += y*y;
    }
    // Ignore weak matches. Subtract only the correlated speaker component,
    // so the child can still interrupt while audio is playing.
    if (!output || !input || (float)dot * dot < .25f * output * input) return;
    float gain = (float)dot / output;
    for (size_t i=0; i<count; i++) {
        float sample = mic[i] - gain * ref[i];
        mic[i] = sample > INT16_MAX ? INT16_MAX : sample < INT16_MIN ? INT16_MIN : (int16_t)sample;
    }
}
