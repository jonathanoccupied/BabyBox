#pragma once

// Use literal wire lengths to verify the new format independently of the parser.
enum { FAST_PACKET = 1604 + 5, FAST_COUNT = 20 };
static uint8_t fast[FAST_PACKET * FAST_COUNT];
static uint8_t mixed[FAST_PACKET * 2 + FRAME_PREFIX + 5];
static unsigned baseline_events;

static int read_fast(void *dst, size_t requested)
{
    assert(connected && requested && requested <= 4096);
    static const uint8_t big[1604 + 196608] = {
        [2] = 3, [3] = 128, [1604] = 255, [1605] = 216,
        [1604 + 196606] = 255, [1604 + 196607] = 217,
    };
    const uint8_t *data = fast;
    size_t length = sizeof fast;
    switch (clip_id) {
    case 131:
        if (!cursor) now_us+=200000;
        if (cursor==FAST_PACKET) now_us+=1170000;
        if (cursor == 4) app_media_pause(true);
        break;
    case 132: data = mixed; length = sizeof mixed; break;
    case 133: data = big; length = sizeof big; break;
    case 134: length = FAST_PACKET - 1; break;
    case 135:
        assert(!cursor && requested == 4);
        memcpy(dst, "\x01\x00\x03\x80", 4); // 196609 bytes
        cursor = 4;
        return 4;
    case 136: if (cursor == FAST_PACKET + 4) app_media_stop(); break;
    case 137:
        if (cursor == 4) assert(app_media_play(fast, FAST_PACKET, true, 138));
        break;
    default: assert(false);
    }
    assert(cursor <= length);
    if (cursor == length) return 0;
    size_t n = requested < length - cursor ? requested : length - cursor;
    if (clip_id != 133 && n > 73) n = 73;
    if (!cursor) n = 1; // split the length and its high bit
    memcpy(dst, data + cursor, n);
    cursor += n;
    return (int)n;
}

static void verify_fast(const int16_t *samples, size_t count)
{
    if (stage != 51) return;
    const size_t pos = samples_out - baseline_samples;
    assert(count == 400);
    assert(app_media_position_ms(131) == (pos<SAMPLE_RATE ? pos / 16 : 1000));
    const size_t frame_no = pos / 800 + 1;
    assert(frames - baseline_frames == (frame_no <= FAST_COUNT ? frame_no : FAST_COUNT));
    for (size_t i = 0; i < count; ++i) {
        int16_t expected = pos + i < SAMPLE_RATE ? (int16_t)(pos + i + 1) : 0;
        assert(samples[i] == expected);
    }
}

static void fast_stream(unsigned id)
{
    baseline_frames = frames;
    baseline_samples = samples_out;
    baseline_events = events;
    assert(app_media_stream(id, id, open_clip, read_fast, close_clip));
}

static void fast_done(unsigned id, unsigned nframes, unsigned samples)
{
    assert(!connected && opens == closes);
    assert(last_event == APP_MEDIA_DONE && last_token == id);
    assert(frames == baseline_frames + nframes);
    assert(samples_out == baseline_samples + samples + SAMPLE_RATE / 10);
}

#include "test_music.h"

static void drive_fast(unsigned wait)
{
    switch (stage) {
    case 49:
        jpeg_case = 9;
        for (unsigned i = 0; i < FAST_COUNT; i++) {
            uint8_t *p = fast + FAST_PACKET * i;
            p[0] = 5;
            p[3] = 128;
            for (unsigned j = 0; j < 800; j++) {
                unsigned sample = i * 800 + j + 1;
                p[4 + j * 2] = (uint8_t)sample;
                p[5 + j * 2] = (uint8_t)(sample >> 8);
            }
            memcpy(p + 1604, "\xff\xd8z\xff\xd9", 5);
        }
        memcpy(mixed, fast, FAST_PACKET);
        memcpy(mixed + FAST_PACKET, video, sizeof video);
        memcpy(mixed + FAST_PACKET + sizeof video, fast, FAST_PACKET);
        baseline_samples = samples_out;
        assert(!app_media_play(fast, 1607, true, 130));
        assert(app_media_play(fast, FAST_PACKET, true, 130));
        break;
    case 50:
        fast_done(130, 1, 800);
        fast_stream(131);
        break;
    case 51:
        assert(wait == 20 && connected && cursor == 77);
        assert(!app_media_position_ms(131));
        assert(samples_out == baseline_samples && frames == baseline_frames);
        app_media_pause(false);
        break;
    case 52:
        fast_done(131, FAST_COUNT, SAMPLE_RATE);
        assert(strstr(timing,"frames=20 ") && strstr(timing,"open_ms=400 "));
        assert(strstr(timing,"first_ms=604 ") && strstr(timing,"read_ms=1370 "));
        assert(strstr(timing,"max_read_ms=1170 ") && strstr(timing,"max_decode_ms=3 "));
        assert(strstr(timing,"max_publish_ms=1 ") && strstr(timing,"max_write_ms=25"));
        assert(cursor == sizeof fast);
        fast_stream(132);
        break;
    case 53:
        fast_done(132, 3, 3200); // 50 ms + 100 ms + 50 ms
        fast_stream(133);
        break;
    case 54:
        fast_done(133, 1, 800);
        assert(cursor == 1604 + 196608);
        fast_stream(134);
        break;
    case 55: case 56:
        assert(last_event == APP_MEDIA_ERROR && last_token == stage + 79);
        assert(!connected && opens == closes && frames == baseline_frames);
        assert(samples_out == baseline_samples && cursor == (stage == 55 ? FAST_PACKET - 1 : 4));
        fast_stream(stage + 80);
        break;
    case 57:
        assert(events == baseline_events && !connected && opens == closes);
        assert(frames == baseline_frames + 1 && samples_out == baseline_samples + 800);
        fast_stream(137);
        break;
    case 58:
        fast_done(138, 1, 800);
        assert(events == baseline_events + 1);
        puts("20 fps: 20 frames / 16000 samples + 100 ms drain, mixed rates, limits and cancel PASS");
        drive_music();
        break;
    default: drive_music();
    }
}
