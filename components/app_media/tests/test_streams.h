#pragma once

// Script the worker via its public API. Reads deliberately fragment both length and payload.
static uint8_t wire[(FRAME_PREFIX + 5) * 2];
static bool connected;
static unsigned clip_id, opens, closes, baseline_frames, baseline_samples;
static size_t cursor;

static bool open_clip(unsigned selected)
{
    assert(!connected);
    if (selected == 131) now_us+=400000;
    if (selected == 101) return false;
    if (selected == 115) {
        app_media_stop();
        return false;
    }
    connected = true;
    clip_id = selected;
    cursor = 0;
    opens++;
    return true;
}

static void close_clip(void)
{
    assert(connected);
    connected = false;
    closes++;
}

static int read_clip(void *dst, size_t requested)
{
    assert(connected && requested && requested <= 4096);
    if (clip_id == 114) {
        static const uint8_t large[FRAME_PREFIX + MAX_JPEG] = {
            [2] = 3, [FRAME_PREFIX] = 255, [FRAME_PREFIX + 1] = 216,
            [FRAME_PREFIX + MAX_JPEG - 2] = 255, [FRAME_PREFIX + MAX_JPEG - 1] = 217,
        };
        if (cursor == sizeof large) return 0;
        assert(cursor + requested <= sizeof large);
        memcpy(dst, large + cursor, requested);
        cursor += requested;
        return (int)requested;
    }
    if (clip_id == 102) return -1;
    if (clip_id == 103) return (int)requested + 1;
    if (clip_id == 104) return 0;
    size_t available = sizeof wire;
    if (clip_id == 105) available = 1;
    if (clip_id == 106) available--;
    if (clip_id == 107) app_media_stop();
    if (clip_id == 108) {
        assert(!cursor);
        assert(app_media_play(pcm, sizeof pcm, false, 990));
    }
    if (clip_id == 109 && !cursor) app_media_pause(true);
    if (clip_id == 110 && !cursor) {
        assert(app_media_stream(111, 111, open_clip, read_clip, close_clip));
    }
    const size_t step = cursor ? 71 : 1;
    const size_t count = step > requested ? requested : step;
    const size_t take = count < available - cursor ? count : available - cursor;
    memcpy(dst, wire + cursor, take);
    cursor += take;
    return (int)take;
}

static void play_clip(unsigned id)
{
    assert(app_media_stream(id, id, open_clip, read_clip, close_clip));
}

#include "test_spoken.h"

static void drive_streams(unsigned wait)
{
    switch (stage) {
    case 14:
        assert(!app_media_stream(1, 1, NULL, read_clip, close_clip));
        assert(!app_media_stream(1, 1, open_clip, NULL, close_clip));
        assert(!app_media_stream(1, 1, open_clip, read_clip, NULL));
        video[0] = 5;
        memcpy(wire, video, sizeof video);
        memcpy(wire + sizeof video, video, sizeof video);
        baseline_frames = frames;
        baseline_samples = samples_out;
        play_clip(100);
        break;
    case 15:
        assert(opens == 1 && closes == 1 && frames == baseline_frames + 2);
        assert(samples_out == baseline_samples + 3 * SAMPLE_RATE / 10);
        assert(last_event == APP_MEDIA_DONE && last_token == 100);
        play_clip(101);
        break;
    case 16: case 17: case 18: case 19: case 20: case 21:
        assert(last_event == APP_MEDIA_ERROR && last_token == stage + 85);
        assert(opens == closes && !connected);
        play_clip(stage + 86);
        break;
    case 22:
        assert(last_token == 106 && opens == closes && !connected);
        assert(cursor == 1);
        play_clip(108);
        break;
    case 23:
        assert(last_event == APP_MEDIA_DONE && last_token == 990 && opens == closes);
        // Audio in an MJPEG package still checks packet boundaries and
        // preserves the exact PCM stream without invoking JPEG at all.
        baseline_frames = frames;
        jpeg_case = 7; // the mock codec would fail if called
        baseline_samples = samples_out;
        assert(!app_media_stream_audio(109, 109, open_clip, NULL, close_clip));
        assert(app_media_stream_audio(109, 109, open_clip, read_clip, close_clip));
        break;
    case 24:
        assert(wait == 20 && connected && cursor == 1);
        app_media_pause(false);
        break;
    case 25:
        assert(last_event == APP_MEDIA_DONE && last_token == 109 && opens == closes);
        assert(frames == baseline_frames);
        assert(samples_out == baseline_samples + 3 * SAMPLE_RATE / 10);
        jpeg_case = 0;
        play_clip(110);
        break;
    case 26:
        assert(last_event == APP_MEDIA_DONE && last_token == 111 && opens == closes);
        memset(wire, 255, 4);
        play_clip(112);
        break;
    case 27:
        assert(last_event == APP_MEDIA_ERROR && last_token == 112 && cursor == 4);
        assert(!connected && opens == closes);
        memcpy(wire, video, sizeof video);
        jpeg_case = 1;
        play_clip(113);
        break;
    case 28:
        assert(last_event == APP_MEDIA_ERROR && last_token == 113 && opens == closes);
        jpeg_case = 0;
        play_clip(109);
        break;
    case 29:
        assert(wait == 20 && connected && cursor == 1);
        app_media_stop();
        break;
    case 30:
        assert(last_token == 113 && !connected && opens == closes);
        baseline_frames = frames;
        jpeg_case = 9;
        play_clip(114);
        break;
    case 31:
        assert(cursor == MAX_JPEG + FRAME_PREFIX && frames == baseline_frames + 1);
        assert(last_event == APP_MEDIA_DONE && last_token == 114 && opens == closes);
        play_clip(115);
        break;
    case 32:
        assert(last_token == 114 && !connected && opens == closes);
        app_media_record(116);
        break;
    case 33: {
        static int16_t one_second[SAMPLE_RATE];
        for (int i = 0; i < SAMPLE_RATE; ++i) one_second[i] = (i & 1) ? -4096 : 4096;
        app_media_pcm(one_second, SAMPLE_RATE);
        app_media_finish_on_wake();
        break;
    }
    case 34:
        assert(last_event == APP_MEDIA_EMPTY && last_token == 116 && app_media_message_count() == 1);
        app_media_record(117);
        break;
    case 35: {
        static int16_t samples[SAMPLE_RATE + 2111];
        for (int i = 0; i < SAMPLE_RATE + 2111; ++i) samples[i] = (i & 1) ? -4096 : 4096;
        app_media_pcm(samples, SAMPLE_RATE + 2111);
        app_media_finish_on_wake();
        break;
    }
    case 36:
        assert(last_event == APP_MEDIA_SAVED && last_token == 117 && app_media_message_count() == 2);
        baseline_samples = samples_out;
        assert(app_media_message(0, 118));
        break;
    case 37:
        assert(last_event == APP_MEDIA_DONE && last_token == 118);
        assert(samples_out - baseline_samples == 2111 + SAMPLE_RATE / 10);
        drive_spoken(wait);
        break;
    default: drive_spoken(wait);
    }
}
