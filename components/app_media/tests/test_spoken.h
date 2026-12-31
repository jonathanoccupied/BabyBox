#pragma once

// Raw speech can pause or change source inside a blocking read. Its PCM must
// survive pause, while cancelled bytes must never reach the reference or codec.
static int16_t phrase[1025];
static size_t spoken_samples;

static int read_phrase(void *dst, size_t requested)
{
    assert(connected && requested && !(requested & 1) && requested <= 800);
    switch (clip_id) {
    case 121: return -1;
    case 122: return 1;
    case 123: return (int)requested + 2;
    case 124: return 0;
    case 125: app_media_stop(); break;
    case 126: assert(app_media_play(pcm, sizeof pcm, false, 127)); break;
    case 128: if (!cursor) app_media_pause(true); break;
    }
    size_t remaining = sizeof phrase - cursor;
    size_t take = remaining < requested ? remaining : requested;
    if (take > 266) take = 266;
    memcpy(dst, (uint8_t *)phrase + cursor, take);
    cursor += take;
    return (int)take;
}

static void speak(unsigned clip)
{
    assert(app_media_speak(clip, clip, open_clip, read_phrase, close_clip));
}

static void verify_spoken(const int16_t *samples, size_t count)
{
    if (!connected || clip_id < 120 || clip_id > 129) return;
    assert(clip_id == 120 || clip_id == 128 || clip_id == 129);
    assert(app_media_position_ms(clip_id) == (spoken_samples<1025 ? spoken_samples/16 : 64));
    for (size_t i = 0; i < count; ++i) {
        const int16_t expected = spoken_samples < 1025 ? phrase[spoken_samples] : 0;
        assert(samples[i] == expected);
        spoken_samples++;
    }
}

#include "test_fast.h"

static void drive_spoken(unsigned wait)
{
    switch (stage) {
    case 37:
        assert(!app_media_speak(120, 120, NULL, read_phrase, close_clip));
        assert(!app_media_speak(120, 120, open_clip, NULL, close_clip));
        assert(!app_media_speak(120, 120, open_clip, read_phrase, NULL));
        baseline_frames = frames;
        jpeg_case = 1;
        for (size_t i = 0; i < 1025; ++i) phrase[i] = (int16_t)(i - 512);
        speak(120);
        break;
    case 38:
        assert(last_event == APP_MEDIA_DONE && last_token == 120 && opens == closes);
        assert(spoken_samples == 1025 + SAMPLE_RATE / 10 && frames == baseline_frames);
        spoken_samples = 0;
        assert(app_media_position_ms(120)==64);
        speak(120); // replay
        assert(!app_media_position_ms(120));
        break;
    case 39:
        assert(last_event == APP_MEDIA_DONE && last_token == 120 && opens == closes);
        assert(spoken_samples == 1025 + SAMPLE_RATE / 10);
        spoken_samples = 0;
        speak(121);
        break;
    case 40: case 41: case 42: case 43:
        assert(last_event == APP_MEDIA_ERROR && last_token == stage + 81 && opens == closes);
        speak(stage + 82);
        break;
    case 44:
        assert(last_token == 124 && opens == closes);
        speak(126);
        break;
    case 45:
        assert(last_event == APP_MEDIA_DONE && last_token == 127 && opens == closes);
        speak(128);
        break;
    case 46:
        assert(wait == 20 && !spoken_samples && cursor == 266 && connected);
        app_media_pause(false);
        break;
    case 47:
        assert(last_event == APP_MEDIA_DONE && last_token == 128 && opens == closes);
        assert(spoken_samples == 1025 + SAMPLE_RATE / 10 && frames == baseline_frames);
        spoken_samples = 0;
        fail_writes = true;
        speak(129);
        break;
    case 48:
        assert(last_event == APP_MEDIA_ERROR && last_token == 129 && opens == closes);
        fail_writes = false;
        speak(101); // open fails
        break;
    case 49:
        assert(last_event == APP_MEDIA_ERROR && last_token == 101 && opens == closes);
        assert(!connected && frames == baseline_frames);
        drive_fast(wait);
        break;
    default: drive_fast(wait);
    }
}
