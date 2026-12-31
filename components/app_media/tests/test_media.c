#include "media_core.h"
#include "message_store.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint8_t flash[LOG_BYTES];
static uint8_t msg[MAX_SAMPLES];
static uint8_t packet[FRAME_PREFIX + MAX_JPEG + 1];
static unsigned writes;
static int bad_read, fail_write, fail_erase;
static size_t corrupt_at = SIZE_MAX;
static size_t unreadable_at = SIZE_MAX;

static bool read_page(size_t at, void *out, size_t len)
{
    assert(at + len <= sizeof flash);
    if (bad_read || at == unreadable_at) return false;
    memcpy(out, flash + at, len);
    return true;
}

static bool erase_pages(size_t at, size_t len)
{
    assert((at % PAGE_BYTES == 0) && (len % PAGE_BYTES == 0) && at + len <= sizeof flash);
    if (fail_erase) return false;
    memset(flash + at, 255, len);
    return true;
}

static bool write_page(size_t at, const void *data, size_t len)
{
    assert(at + len <= sizeof flash);
    writes++;
    if (writes == (unsigned)fail_write) return false;
    for (size_t i = 0; i < len; ++i) assert(flash[at+i] == 255);
    memcpy(flash + at, data, len);
    if (at == corrupt_at) flash[at] ^= 1;
    return true;
}

static void test_log(void)
{
    const message_io_t io = {read_page, erase_pages, write_page};
    message_log_t a, b;
    memset(flash, 255, sizeof flash);
    assert(message_scan(&a, io) && a.count == 0);
    assert(!message_load(&a, 0, msg));
    assert(!message_append(&a, msg, 0));
    assert(!message_append(&a, msg, MAX_SAMPLES + 1));
    memset(msg, 37, 4123);
    assert(message_append(&a, msg, 4123) && a.count == 1);
    memset(msg, 16, MAX_SAMPLES);
    fail_erase = 1;
    assert(!message_append(&a, msg, MAX_SAMPLES));
    fail_erase = 0;
    fail_write = writes + 2; // payload written, header lost on power failure
    assert(!message_append(&a, msg, MAX_SAMPLES));
    assert(message_scan(&b, io) && b.count == 1);
    assert(message_append(&b, msg, MAX_SAMPLES));
    assert(message_scan(&a, io) && a.count == 2);
    assert(message_load(&a, 1, msg) == 4123 && msg[0] == 37 && msg[4122] == 37);
    assert(message_load(&a, 0, msg) == MAX_SAMPLES && msg[0] == 16);
    assert(!message_load(&a, -1, msg) && !message_load(&a, 2, msg));
    flash[2 * PAGE_BYTES + 25] ^= 1;
    assert(message_load(&a, 0, msg) == 0);
    for (int i = 0; i < 5; i++) assert(message_append(&a, msg, MAX_SAMPLES));
    assert(!message_append(&a, msg, MAX_SAMPLES));
    assert(message_load(&a, a.count - 1, msg) == 4123 && msg[0] == 37);
    flash[4] ^= 1;
    assert(!message_load(&a, a.count - 1, msg));
    bad_read = 1;
    assert(!message_load(&a, 0, msg));
    assert(!message_scan(&a, io));
    bad_read = 0;
}

static void test_recovery(void)
{
    const message_io_t io = {read_page, erase_pages, write_page};
    message_log_t a, b;
    memset(flash, 255, sizeof flash);
    assert(message_scan(&a, io));
    for (int i = 1; i <= 3; i++) {
        memset(msg, i, 2500);
        assert(message_append(&a, msg, 2500));
    }
    flash[PAGE_BYTES + 1800] ^= 1;
    assert(message_scan(&b, io) && b.count == 2);
    assert(message_load(&b, 0, msg) == 2500 && msg[0] == 3);
    assert(message_load(&b, 1, msg) == 2500 && msg[0] == 1);

    unreadable_at = 2 * PAGE_BYTES + 16;
    assert(!message_scan(&a, io));
    assert(!message_append(&a, msg, 2500)); // an unreadable tail may still be occupied
    unreadable_at = SIZE_MAX;
    assert(message_scan(&a, io) && a.count == 2);
    assert(message_load(&a, 0, msg) == 2500 && msg[0] == 3);
    for (int i = 0; i < 4; i++) {
        const size_t point = 3 * PAGE_BYTES + ((i & 1) ? 0 : 16);
        if (i < 2) corrupt_at = point;
        else unreadable_at = point;
        memset(msg, 89, 2500);
        assert(!message_append(&a, msg, 2500) && a.count == 2);
        assert(message_load(&a, 0, msg) == 2500 && msg[0] == 3);
        corrupt_at = unreadable_at = SIZE_MAX;
        assert(message_scan(&b, io) && b.count == 2);
        assert(message_load(&b, 0, msg) == 2500 && msg[0] == 3);
    }
    memset(msg, 93, 2500);
    assert(message_append(&a, msg, 2500));
    assert(message_scan(&b, io) && b.count == 3);
    assert(message_load(&b, 0, msg) == 2500 && msg[0] == 93);
    assert(message_load(&b, 1, msg) == 2500 && msg[0] == 3);
}

static void test_capture(void)
{
    int16_t samples[160];
    capture_t cap = {.bytes = msg};
    memset(samples, 0, sizeof samples);
    for (int i = 0; i < 1999; i++) assert(!capture_feed(&cap, samples, 160));
    assert(capture_feed(&cap, samples, 192)); // trim at 20s
    assert(cap.used == MAX_SAMPLES && !capture_size(&cap));
    cap = (capture_t){.bytes = msg};
    samples[0] = -32768;
    assert(!capture_feed(&cap, samples, 160));
    assert(!capture_size(&cap)); // click
    for (int i = 0; i < 160; i++) samples[i] = (i & 1) ? -4096 : 4096;
    for (int i = 0; i < 50; i++) assert(!capture_feed(&cap, samples, 160));
    assert(capture_size(&cap) && capture_size(&cap) <= cap.used);
    memset(samples, 0, sizeof samples);
    for (int i = 0; i < 169; i++) assert(!capture_feed(&cap, samples, 160));
    assert(capture_feed(&cap, samples, 160));
    assert(capture_size(&cap) < cap.used); // trim trailing silence
    assert(!capture_feed(&cap, samples, 160)); // auto-finish signalled once
    assert(decode_voice(msg[0]) < -31000);
    assert(decode_voice(msg[160]) > 3900 && decode_voice(msg[161]) < -3900);
    assert(decode_voice(msg[160 * 60]) == 0);
}

static void test_finish_on_wake(void)
{
    int16_t samples[160];
    capture_t cap = {.bytes = msg};
    assert(!capture_size_before_wake(&cap));
    for (int pass = 0; pass < 3; pass++) {
        cap = (capture_t){.bytes = msg};
        // 500 ms of silence, then 0, 110 or 120 ms of speech, then the wake word.
        memset(samples, 0, sizeof(samples));
        for (int i = 0; i < 50; i++) assert(!capture_feed(&cap, samples, 160));
        for (int i = 0; i < 160; i++) samples[i] = (i & 1) ? -4096 : 4096;
        int voice = pass == 2 ? 12 : pass == 1 ? 11 : 0;
        for (int i = 0; i < voice + 100; i++) assert(!capture_feed(&cap, samples, 160));
        assert(capture_size(&cap) == cap.used);
        assert(capture_size_before_wake(&cap) == (pass == 2 ? cap.used - SAMPLE_RATE : 0));
    }
    cap = (capture_t){.bytes = msg};
    for (int i = 0; i < 99; i++) assert(!capture_feed(&cap, samples, 160));
    assert(!capture_size_before_wake(&cap));
    memset(samples, 0, sizeof(samples));
    for (int i = 0; i < 130; i++) assert(!capture_feed(&cap, samples, 160));
    assert(capture_size_before_wake(&cap) == capture_size(&cap)); // ordinary tail is shorter
}

static void test_stream(void)
{
    media_frame_t f = {0};
    uint8_t *p = packet + 1;
    assert(media_jpeg_size((const uint8_t[]){0, 0, 3, 0}) == 196608);
    assert(!media_jpeg_size((const uint8_t[]){1, 0, 3, 0}));
    assert(!split_frame(NULL, 0, &f));
    assert(!split_frame(p, FRAME_PREFIX - 1, &f));
    memset(p, 255, 4);
    assert(!split_frame(p, FRAME_PREFIX + MAX_JPEG, &f));
    memset(p, 0, 4);
    assert(!split_frame(p, FRAME_PREFIX, &f));
    p[0] = 9;
    assert(!split_frame(p, FRAME_PREFIX + 9, &f)); // no JPEG markers
    p[FRAME_PREFIX] = p[FRAME_PREFIX + 7] = 255;
    p[FRAME_PREFIX + 1] = 216;
    p[FRAME_PREFIX + 8] = 217;
    assert(!split_frame(p, FRAME_PREFIX + 8, &f));
    assert(split_frame(p, FRAME_PREFIX + 9, &f));
    assert(f.pcm == &p[4] && f.jpeg == &p[FRAME_PREFIX] && f.size == 9 && f.pcm_size == 3200);
    // The high flag is outside the JPEG length, even on an unaligned packet.
    assert(media_jpeg_size((const uint8_t[]){0, 0, 3, 128}) == MAX_JPEG);
    assert(!media_jpeg_size((const uint8_t[]){1, 0, 3, 128}));
    assert(!media_jpeg_size((const uint8_t[]){5, 0, 0, 129}));
    assert(!media_jpeg_size((const uint8_t[]){0, 0, 0, 128}));
    p[3] = 128;
    assert(!split_frame(p, 3, &f));
    assert(!split_frame(p, 1603, &f));
    assert(!split_frame(p, 1604 + 9, &f));
    memcpy(p + 1604, p + FRAME_PREFIX, 9);
    assert(!split_frame(p, 1604 + 8, &f));
    assert(split_frame(p, 1604 + 9, &f));
    assert(f.pcm == p + 4 && f.jpeg == p + 1604 && f.size == 9 && f.pcm_size == 1600);
    p[3] = 0;
    assert(!split_frame(p, 1604 + 9, &f));
}

int main(void)
{
    test_capture();
    test_finish_on_wake();
    test_stream();
    test_log();
    test_recovery();
    puts("media formats, recording, recovery and persistent storage PASS");
}
