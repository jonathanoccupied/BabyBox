// SPDX-License-Identifier: Apache-2.0
// Included by test_cloud.c. No PCM pointer is kept across capture calls.
static unsigned previews, endings, preview_route, end_route;
static size_t preview_count;

static void partial_cb(const int16_t *pcm, size_t count, unsigned route, bool final)
{
    assert((route & MODE_MASK) == APP_SPEECH_COMMAND);
    if (final) {
        assert(!pcm && !count && end_route != route);
        end_route = route;
        ++endings;
        return;
    }
    assert(online && atomic_load(&requested) == route && route != end_route);
    assert(pcm && count >= 10400 && count <= 80000);
    if (preview_route == route) assert(count > preview_count);
    for (size_t i = 0; i < count; ++i) {
        assert(pcm[i] == 73 || !pcm[i] || abs(pcm[i]) == 245);
    }
    preview_route = route;
    preview_count = count;
    ++previews;
}

static void partial_timing_test(void)
{
    unsigned start = previews, before = endings, sent = notified;
    unsigned route = app_speech_set_mode(APP_SPEECH_COMMAND);
    input_frames(6, 14000); // Previous message still draining from the codec.
    input_frames(20, 245);
    assert(previews == start && endings == before);
    capture_step(captured);
    assert(previews == start + 1 && preview_route == route);
    assert(preview_count == 27*512 - FLUSH_SAMPLES);
    input_frames(23, 245);
    assert(previews == start + 1);
    capture_step(captured);
    assert(previews == start + 2 && preview_count == 51*512 - FLUSH_SAMPLES);
    input_frames(16, 0);
    assert(endings == before + 1 && end_route == route && notified == sent + 1);
    assert(previews == start + 2);
    run_recognition(captured->cloud);
    input_frames(2, 0);
    assert(endings == before + 1 && uploaded_samples == preview_count + PADDING);

    route = app_speech_set_mode(APP_SPEECH_COMMAND);
    input_frames(50, 0);
    input_frames(20, 245);
    assert(previews == start + 2); // Leading silence never earns speech credit.
    capture_step(captured);
    assert(previews == start + 3 && preview_count == 21*512 + PADDING);
    app_speech_set_mode(APP_SPEECH_MUTED);
    capture_step(captured);
    assert(end_route == route && endings == before + 2);
}

static void partial_cancel_test(void)
{
    enum { REPLACE, DURING_READ, MIC_ERROR, NETWORK_LOSS, WAKE };
    for (int reason = REPLACE; reason <= WAKE; ++reason) {
        unsigned start = previews, before = endings, sent = notified;
        unsigned route = app_speech_set_mode(APP_SPEECH_COMMAND);
        input_frames(28, 245);
        assert(previews == start + 1 && preview_route == route && endings == before);
        if (reason == REPLACE) app_speech_set_mode(APP_SPEECH_COMMAND);
        if (reason == DURING_READ) mode_during_read = APP_SPEECH_RECORDING;
        if (reason == MIC_ERROR) read_error = 1;
        if (reason == NETWORK_LOSS) online = false;
        if (reason == WAKE) wake_status = WAKENET_DETECTED;
        capture_step(captured);
        assert(endings == before + 1 && end_route == route && notified == sent);
        online = true;
        read_error = 0;
        wake_status = WAKENET_NO_DETECT;
        app_speech_set_mode(APP_SPEECH_PASSIVE);
        input_frames(40, 16000);
        assert(previews == start + 1 && notified == sent);
        assert(endings == before + (reason == REPLACE ? 2 : 1));
    }
}

static void partial_tests(void)
{
    online = true;
    wake_status = WAKENET_NO_DETECT;
    detection = ESP_MN_STATE_DETECTING;
    partial_timing_test();
    partial_cancel_test();
    unsigned start = previews, before = endings;
    int modes[] = {APP_SPEECH_MUTED, APP_SPEECH_RECORDING, APP_SPEECH_PASSIVE};
    for (size_t i = 0; i < sizeof modes / sizeof modes[0]; ++i) {
        app_speech_set_mode(modes[i]);
        input_frames(40, 16000);
    }
    online = false;
    app_speech_set_mode(APP_SPEECH_COMMAND);
    input_frames(40, 16000);
    online = true;
    input_frames(40, 16000); // Connectivity must be latched at command start.
    assert(previews == start && endings == before);
    unsigned silent = app_speech_set_mode(APP_SPEECH_COMMAND);
    input_frames(170, 0);
    assert(previews == start && endings == before + 1 && end_route == silent);
    unsigned short_turn = speak_command();
    assert(previews == start && endings == before + 2 && end_route == short_turn);
    run_recognition(captured->cloud);
    capture_step(captured);
}
