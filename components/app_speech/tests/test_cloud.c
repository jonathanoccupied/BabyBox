// SPDX-License-Identifier: Apache-2.0
// Included by the host harness. Execute the worker and the capture steps in a
// deterministic order to cover interruption before, during and after ASR.
static unsigned calls;
static int cloud_answer;
static unsigned cloud_clip = 97;
static bool interrupt_asr;
static size_t uploaded_samples;
static void (*during_recognition)(void);
static int expected_voice = 245;

unsigned xTaskNotifyGive(TaskHandle_t worker)
{
    assert(worker == captured->cloud);
    assert(app_speech_thinking());
    ++notified;
    return pdPASS;
}

unsigned ulTaskNotifyTake(int clear, int ticks)
{
    assert(clear == pdTRUE && ticks == portMAX_DELAY);
    return 1;
}

static int recognize(const int16_t *samples, size_t count, unsigned *clip)
{
    assert(online && count >= 1600 && count <= 80000);
    assert(app_speech_thinking());
    unsigned owner = app_speech_recognition_route();
    assert(owner && owner == captured->cloud->job.route);
    unsigned voiced = 0;
    for (size_t i = 0; i < count; ++i) {
        assert(samples[i] == 73 || samples[i] == 0 || abs(samples[i]) == expected_voice);
        if (samples[i] == expected_voice) ++voiced;
    }
    assert(voiced > 800);
    ++calls;
    uploaded_samples = count;
    *clip = cloud_clip;
    if (during_recognition) {
        void (*hook)(void) = during_recognition;
        during_recognition = NULL;
        hook();
        // A subsequent command must not overwrite an in-flight HTTP body.
        for (size_t i = 0; i < count; ++i) {
            assert(samples[i] == 73 || samples[i] == 0 || abs(samples[i]) == expected_voice);
            if (samples[i] == expected_voice) --voiced;
        }
        assert(!voiced);
    }
    if (interrupt_asr) {
        app_speech_set_mode(APP_SPEECH_RECORDING);
        assert(!app_speech_thinking());
        test_level = 16000;
        capture_step(captured);
        interrupt_asr = false;
    }
    // A newer utterance can be queued while the old worker still synthesizes.
    assert(app_speech_recognition_route()==owner);
    return cloud_answer;
}

static void input_frames(unsigned frames, int level)
{
    test_level = level;
    while (frames--) capture_step(captured);
}

static unsigned speak_command(void)
{
    online = true;
    unsigned route = app_speech_set_mode(APP_SPEECH_COMMAND);
    unsigned before = notified;
    input_frames(3, 14000); // I2S tail from previous mode, never uploaded.
    input_frames(7, 245);
    assert(!app_speech_thinking());
    input_frames(32, 0);
    assert(notified == before + 1);
    assert(app_speech_thinking());
    return route;
}

static void cloud_route_tests(void)
{
    int before = event_count;
    unsigned route = speak_command();
    assert(!app_speech_recognition_route());
    assert(event_count == before);
    cloud_answer = APP_SPEECH_VIDEO;
    run_recognition(captured->cloud);
    assert(!app_speech_recognition_route());
    assert(app_speech_thinking() && app_speech_route_thinking(route));
    assert(event_count == before);
    capture_step(captured);
    assert(event_count == ++before && last_event == APP_SPEECH_VIDEO);
    assert(event_route == route && event_clip == 97 && calls == 1);
    // The microphone has switched to PASSIVE, but the render task still
    // owns the old route until it consumes the event in its queue.
    assert(!app_speech_thinking() && app_speech_route_thinking(route));
    capture_step(captured);
    assert(app_speech_route_thinking(route));
    unsigned next = app_speech_set_mode(APP_SPEECH_COMMAND);
    assert(!app_speech_route_thinking(next));
    assert(!app_speech_route_thinking(app_speech_set_mode(APP_SPEECH_MUTED)));
    for (int action=APP_SPEECH_MUSIC; action<=APP_SPEECH_LISTEN; ++action) {
        route = speak_command();
        cloud_answer = action;
        run_recognition(captured->cloud);
        capture_step(captured);
        assert(event_count == ++before && event_route == route && last_event == action && event_clip == 97);
    }
    int answers[] = {0, 22, -1, APP_SPEECH_TIMEOUT, APP_SPEECH_MISSING, APP_SPEECH_CLARIFY};
    for (size_t i = 0; i < sizeof(answers) / sizeof(answers[0]); ++i) {
        route = speak_command();
        cloud_answer = answers[i];
        run_recognition(captured->cloud);
        capture_step(captured);
        assert(event_count == ++before && !event_clip && event_route == route);
        assert(last_event == (i < 3 ? APP_SPEECH_MUSIC : i == 3 ? APP_SPEECH_SERVICE_ERROR : answers[i]));
    }
    route = speak_command();
    online = false;
    run_recognition(captured->cloud);
    capture_step(captured);
    assert(event_route == route && !event_clip && last_event == APP_SPEECH_MUSIC);
}

static void agent_action_tests(void)
{
    static const struct { int action; unsigned clip; int expected; } cases[] = {
        {22,0,22}, {24,0,24}, {25,0,25}, {26,0,26}, {23,1,23}, {23,0x5fffffffu,23},
        {4,0x80000001u,4}, {4,0x80000400u,4}, {4,0x60000000u,4}, {4,0x7ffffffeu,4},
        {27,1,27}, {27,85,27}, {28,0,28}, {29,0,29}, {21,0,21},
        {27,0,29}, {27,86,29}, {27,UINT32_MAX,29}, {23,0,29}, {23,0x60000001u,29},
        {4,0x80000000u,29}, {4,0x80000401u,29}, {4,0x7fffffffu,29},
        {3,0x60000006u,29}, {2,0x80000001u,29}, {25,3,29}, {5,1,29}, {30,1,29}
    };
    int events = event_count;
    detection = ESP_MN_STATE_DETECTING;
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        unsigned route = speak_command();
        cloud_answer = cases[i].action;
        cloud_clip = cases[i].clip;
        run_recognition(captured->cloud);
        capture_step(captured);
        assert(event_count == ++events && event_route == route);
        assert(last_event == cases[i].expected);
        assert(event_clip == (last_event == 29 ? 0 : cloud_clip));
    }
    // A valid answer near the budget may still start, later commands cannot.
    unsigned route = speak_command();
    captured->cloud->waited = 13500 * (SPEECH_RATE / 1000);
    cloud_answer = 27;
    cloud_clip = 37;
    run_recognition(captured->cloud);
    capture_step(captured);
    assert(event_route == route && last_event == 27 && event_clip == 37);
    speak_command();
    run_recognition(captured->cloud);
    app_speech_set_mode(APP_SPEECH_PASSIVE);
    capture_step(captured);
    assert(event_count == events+1);
    cloud_clip = 97;
    detection = ESP_MN_STATE_DETECTED;
}

static void privacy_tests(void)
{
    unsigned before = calls;
    int events = event_count, recordings = pcm_count;
    online = true;
    wake_status = WAKENET_NO_DETECT;
    app_speech_set_mode(APP_SPEECH_PASSIVE);
    input_frames(180, 16000);
    app_speech_set_mode(APP_SPEECH_MUTED);
    input_frames(180, 16000);
    app_speech_set_mode(APP_SPEECH_RECORDING);
    input_frames(180, 16000);
    assert(pcm_count == recordings + 180 && calls == before && event_count == events);
    // The codec may still have both output and input DMA filled when a
    // playing voice message is interrupted. None of the 192 ms tail may leave.
    app_speech_set_mode(APP_SPEECH_COMMAND);
    input_frames(6, 14000);
    input_frames(9, 245);
    input_frames(32, 0);
    cloud_answer = APP_SPEECH_MUSIC;
    run_recognition(captured->cloud);
    capture_step(captured);
    assert(calls == ++before && event_count == ++events);
    app_speech_set_mode(APP_SPEECH_COMMAND);
    input_frames(12, 10000);
    app_speech_set_mode(APP_SPEECH_RECORDING);
    input_frames(2, 16000);
    assert(pcm_count == recordings + 182);
    speak_command();
    app_speech_set_mode(APP_SPEECH_RECORDING);
    assert(!app_speech_thinking());
    input_frames(2, 16000);
    run_recognition(captured->cloud);
    capture_step(captured);
    assert(pcm_count == recordings + 185 && calls == before && event_count == events);
    speak_command();
    interrupt_asr = true;
    cloud_answer = APP_SPEECH_VIDEO;
    run_recognition(captured->cloud);
    capture_step(captured);
    assert(pcm_count == recordings + 187 && calls == before + 1 && event_count == events);
    speak_command();
    run_recognition(captured->cloud);
    app_speech_set_mode(APP_SPEECH_MUTED);
    capture_step(captured);
    assert(event_count == events);
}

static void global_wake_tests(void)
{
    int modes[] = {APP_SPEECH_MUTED, APP_SPEECH_RECORDING, APP_SPEECH_COMMAND, APP_SPEECH_PASSIVE};
    int events = event_count;
    unsigned submissions = notified;
    online = true;
    for (size_t i=0; i<sizeof(modes)/sizeof(modes[0]); ++i) {
        wake_status = WAKENET_NO_DETECT;
        app_speech_set_mode(APP_SPEECH_PASSIVE);
        input_frames(36, 0);
        int recordings = pcm_count;
        int offline = command_calls;
        unsigned route = app_speech_set_mode(modes[i]);
        wake_status = WAKENET_DETECTED;
        input_frames(8, 15000); // One wake, even if the same detection repeats.
        assert(event_count == ++events && last_event == APP_SPEECH_WAKE);
        assert(event_route == route && !event_clip && notified == submissions);
        assert((pcm_count > recordings) == (modes[i] == APP_SPEECH_RECORDING));
        assert(command_calls == offline);
    }
    wake_status = WAKENET_NO_DETECT;
    input_frames(36, 0);
    speak_command();
    wake_status = WAKENET_DETECTED;
    input_frames(2, 0);
    assert(event_count == ++events && last_event == APP_SPEECH_WAKE);
    assert(!app_speech_thinking());
    unsigned before = calls;
    run_recognition(captured->cloud);
    input_frames(3, 0);
    assert(calls == before && event_count == events);
    wake_status = WAKENET_NO_DETECT;
    input_frames(36, 0);
    mode_during_read = APP_SPEECH_RECORDING;
    wake_status = WAKENET_DETECTED;
    capture_step(captured);
    assert(event_count == events); // A wake cannot cancel a newer route.
    wake_status = WAKENET_NO_DETECT;
}

static void wake_gate_tests(void)
{
    int events = event_count, recordings = pcm_count;
    unsigned calls_before = notified;
    app_speech_set_mode(APP_SPEECH_MUTED);
    input_frames(31, 0);
    assert(captured->wake_used);
    app_speech_allow_wake(false);
    wake_status = WAKENET_DETECTED;
    int detections = wake_calls;
    unsigned sequence = speaker.sequence;
    int16_t output[400] = {30000};
    app_speech_playback(output, 400);
    assert(app_speech_voice_level() && speaker.sequence == sequence);
    input_frames(32, 3000);
    assert(!captured->wake_used && event_count == events && wake_calls == detections);
    app_speech_set_mode(APP_SPEECH_RECORDING);
    input_frames(40, 2000);
    assert(pcm_count == recordings + 40 && event_count == events && wake_calls == detections);
    app_speech_set_mode(APP_SPEECH_PASSIVE);
    input_frames(40, 2000);
    assert(event_count == events && wake_calls == detections);
    unsigned route = speak_command();
    assert(notified == calls_before + 1 && app_speech_route_thinking(route) && wake_calls == detections);
    cloud_answer = APP_SPEECH_MUSIC;
    run_recognition(captured->cloud);
    capture_step(captured);
    assert(event_count == ++events && last_event == APP_SPEECH_MUSIC);

    app_speech_allow_wake(true);
    app_speech_set_mode(APP_SPEECH_PASSIVE);
    input_frames(3, 9000); // Flush three 30 ms hardware buffers on re-entry.
    assert(event_count == events);
    app_speech_allow_wake(true); // An unchanged permission must not restart the guard.
    toggle_during_read = true;
    capture_step(captured);
    assert(event_count == events);
    input_frames(3, 9000);
    disable_during_wake = true;
    capture_step(captured);
    assert(!disable_during_wake && event_count == events);
    app_speech_allow_wake(true);
    input_frames(4, 3000);
    assert(event_count == ++events && last_event == APP_SPEECH_WAKE);
    wake_status = WAKENET_NO_DETECT;
}

static unsigned queued_route;

static void wake_and_ask_again(void)
{
    int events = event_count;
    unsigned submissions = notified;
    wake_status = WAKENET_DETECTED;
    input_frames(2, 0);
    assert(event_count == events + 1 && last_event == APP_SPEECH_WAKE);
    wake_status = WAKENET_NO_DETECT;
    app_speech_set_mode(APP_SPEECH_MUTED);
    input_frames(36, 11000); // Prompt audio, not part of the new question.
    queued_route = app_speech_set_mode(APP_SPEECH_COMMAND);
    input_frames(6, 11000);
    input_frames(9, 555);
    assert(event_count == events + 1 && !app_speech_route_thinking(queued_route));
    input_frames(32, 0);
    assert(event_count == events + 1 && app_speech_route_thinking(queued_route));
    assert(notified == submissions);
}

static void overlapping_question_test(void)
{
    const unsigned before = calls, submissions = notified;
    int events = event_count;
    cloud_answer = APP_SPEECH_VIDEO;
    during_recognition = wake_and_ask_again;
    unsigned old = speak_command();
    run_recognition(captured->cloud);
    assert(queued_route != old && app_speech_route_thinking(queued_route));
    assert(captured->cloud->samples != captured->cloud->job.samples);
    for (size_t i = 0; i < captured->cloud->job.count; ++i) {
        assert(captured->cloud->job.samples[i] == 0);
    }
    assert(calls == before + 1 && event_count == events + 1 && last_event == APP_SPEECH_WAKE);
    capture_step(captured);
    assert(notified == submissions + 2 && event_count == events + 1);
    expected_voice = 555;
    cloud_answer = APP_SPEECH_LISTEN;
    cloud_clip = 0x60000001;
    run_recognition(captured->cloud);
    capture_step(captured);
    assert(calls == before + 2 && event_count == events + 2);
    assert(uploaded_samples == 15 * 512 - FLUSH_SAMPLES + PADDING);
    assert(event_route == queued_route && last_event == APP_SPEECH_LISTEN && event_clip == cloud_clip);
    expected_voice = 245;
    cloud_clip = 97;
}

static void cancel_queued_question_test(void)
{
    enum { CANCEL, EXPIRE, DISCONNECT };
    for (int reason = CANCEL; reason <= DISCONNECT; ++reason) {
        unsigned before = calls, submissions = notified;
        int events = event_count;
        speak_command();
        unsigned fresh = app_speech_set_mode(APP_SPEECH_COMMAND);
        input_frames(16, 5000);
        input_frames(32, 0);
        assert(event_count == events && app_speech_route_thinking(fresh));
        int16_t *queued = captured->cloud->samples;
        size_t count = captured->cloud->count;
        assert(count > 0);
        if (reason == EXPIRE || reason == DISCONNECT) {
            if (reason == DISCONNECT) online = false;
            input_frames(reason == EXPIRE ? 440 : 1, 0);
            assert(event_count == ++events && event_route == fresh && last_event == APP_SPEECH_MUSIC);
            online = true;
        } else {
            app_speech_set_mode(APP_SPEECH_MUTED);
            capture_step(captured);
        }
        for (size_t i = 0; i < count; ++i) assert(queued[i] == 0);
        run_recognition(captured->cloud);
        input_frames(3, 0);
        assert(calls == before && notified == submissions + 1 && event_count == events);
        assert(!app_speech_thinking());
    }
}

static void worker_timeout_test(void)
{
    unsigned before = calls;
    int events = event_count;
    unsigned route = speak_command();
    input_frames(393, 0);
    // A complete ASR + agent + synthesis request can exceed the old 9.6 s limit.
    assert(event_count == events);
    assert(app_speech_thinking());
    input_frames(42, 0);
    assert(event_count == events + 1 && event_route == route && !event_clip);
    assert(!app_speech_thinking());
    assert(last_event == APP_SPEECH_MUSIC);
    // The mic can collect a fresh question while the old POST is still busy.
    unsigned next = app_speech_set_mode(APP_SPEECH_COMMAND);
    assert(!app_speech_thinking());
    capture_step(captured);
    assert(event_count == events + 1 && event_route == route);
    run_recognition(captured->cloud);
    assert(before == calls);
    input_frames(14, 245);
    input_frames(32, 0);
    assert(app_speech_route_thinking(next));
    cloud_answer = APP_SPEECH_VIDEO;
    run_recognition(captured->cloud);
    capture_step(captured);
    assert(calls == before + 1 && event_count == events + 2 && event_route == next);
    assert(last_event == APP_SPEECH_VIDEO);
}

static void replace_command_test(void)
{
    // A new conversational turn can re-enter COMMAND before the old worker
    // gets scheduled. The turn must keep its listening animation throughout.
    unsigned stale = speak_command();
    unsigned before = calls;
    int events = event_count;
    assert(app_speech_set_mode(APP_SPEECH_COMMAND) != stale);
    assert(!app_speech_thinking());
    run_recognition(captured->cloud);
    input_frames(8, 245);
    assert(!app_speech_thinking() && calls == before && event_count == events);
}

static void record_fallback_tests(void)
{
    result.command_id[0] = APP_SPEECH_RECORD;
    int events = event_count;
    const int invalid[] = {0, -1, 22, APP_SPEECH_RECORD}; // Last response has an illegal clip ID.
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
        unsigned route = speak_command();
        cloud_answer = invalid[i];
        run_recognition(captured->cloud);
        capture_step(captured);
        assert(event_count == ++events && event_route == route && !event_clip);
        assert(last_event == APP_SPEECH_SERVICE_ERROR);
    }
    // A network drop partway through a command must not turn it into an offline recording.
    app_speech_set_mode(APP_SPEECH_COMMAND);
    input_frames(12, 245);
    online = false;
    capture_step(captured);
    assert(event_count == ++events && last_event == APP_SPEECH_SERVICE_ERROR);
    speak_command();
    online = false;
    run_recognition(captured->cloud);
    capture_step(captured);
    assert(event_count == ++events && last_event == APP_SPEECH_SERVICE_ERROR);

    // Timeout, followed by another online command while the old worker is occupied.
    speak_command();
    input_frames(440, 0);
    assert(event_count == ++events && last_event == APP_SPEECH_SERVICE_ERROR);
    app_speech_set_mode(APP_SPEECH_COMMAND);
    capture_step(captured);
    assert(event_count == events);
    run_recognition(captured->cloud);
    online = false;
    capture_step(captured);
    assert(event_count == ++events && last_event == APP_SPEECH_TIMEOUT); // No voice yet.
    online = true;

    // A positive response must arrive before the deadline, including the final polling interval.
    cloud_clip = 0;
    cloud_answer = APP_SPEECH_RECORD;
    speak_command();
    captured->cloud->waited = WAIT_LIMIT - 1;
    run_recognition(captured->cloud);
    capture_step(captured);
    assert(event_count == ++events && last_event == APP_SPEECH_SERVICE_ERROR);
    speak_command();
    run_recognition(captured->cloud);
    capture_step(captured);
    assert(event_count == ++events && last_event == APP_SPEECH_RECORD && !event_clip);
    online = false;
    app_speech_set_mode(APP_SPEECH_COMMAND);
    capture_step(captured);
    assert(event_count == ++events && last_event == APP_SPEECH_RECORD && !event_clip);
    unsigned clip = 0;
    assert(speech_cloud_result(NULL, APP_SPEECH_RECORD, &clip) == APP_SPEECH_RECORD);
    online = true;
    result.command_id[0] = APP_SPEECH_MUSIC;
    cloud_clip = 97;
}

static void publish_early(void)
{
    const unsigned clip = 0x60000005;
    int events = event_count;
    unsigned route = app_speech_recognition_route();
    assert(app_speech_turn_active());
    assert(!app_speech_reply_ready(999)); // never allow a normal media ID
    assert(app_speech_reply_ready(clip));
    assert(!app_speech_reply_ready(clip + 1));
    capture_step(captured);
    assert(event_count == events + 1 && event_route == route && event_clip == clip);
    assert(last_event == APP_SPEECH_LISTEN && atomic_load(&captured->cloud->busy));
    input_frames(5, 0);
    assert(event_count == events + 1);
    assert(app_speech_turn_active()); // the UI switched to passive to play this answer
    assert(!app_speech_reply_ready(clip));
    app_speech_set_mode(APP_SPEECH_COMMAND);
    assert(!app_speech_turn_active()); // interrupted by a new utterance
}

static void late_early_reply(void)
{
    unsigned old = app_speech_recognition_route();
    assert(app_speech_set_mode(APP_SPEECH_MUTED) != old);
    assert(!app_speech_turn_active());
    assert(!app_speech_reply_ready(0x60000007));
}

static void streaming_question_test(void)
{
    assert(!app_speech_reply_ready(0x60000008));
    int events = event_count;
    speak_command();
    during_recognition = publish_early;
    cloud_answer = APP_SPEECH_LISTEN;
    run_recognition(captured->cloud);
    capture_step(captured);
    assert(event_count == events + 1);
    speak_command();
    during_recognition = late_early_reply;
    run_recognition(captured->cloud);
    capture_step(captured);
    assert(event_count == events + 1 && !app_speech_thinking());
    speak_command();
    capture_step(captured);
    assert(event_count == events + 1);
    run_recognition(captured->cloud);
    capture_step(captured);
    assert(event_count == events + 2 && event_clip == cloud_clip);
}

static void heard_question_tests(void)
{
    detection = ESP_MN_STATE_DETECTING; // No local command can answer this question.
    int events = event_count;
    unsigned route = speak_command();
    cloud_answer = 0;
    run_recognition(captured->cloud);
    capture_step(captured);
    assert(event_count == ++events && last_event == APP_SPEECH_SERVICE_ERROR && event_route == route);
    route = speak_command();
    input_frames(440, 0);
    assert(event_count == ++events && last_event == APP_SPEECH_SERVICE_ERROR && event_route == route);
    run_recognition(captured->cloud);
    capture_step(captured);
    assert(event_count == events);
    route = speak_command();
    read_error = 1; // A transient microphone failure during inference is not silence.
    capture_step(captured);
    read_error = 0;
    assert(event_count == ++events && last_event == APP_SPEECH_UNHEARD && event_route == route);
    run_recognition(captured->cloud);
    // A 384 ms pause inside a sentence must not prematurely submit the clip.
    unsigned before = notified;
    route = app_speech_set_mode(APP_SPEECH_COMMAND);
    input_frames(7, 0);
    input_frames(14, 245);
    input_frames(12, 0);
    assert(notified == before);
    input_frames(3, 245);
    input_frames(16, 0); // 512 ms, down from 704 ms
    assert(notified == before + 1 && app_speech_route_thinking(route));
    cloud_answer = APP_SPEECH_LISTEN;
    run_recognition(captured->cloud);
    capture_step(captured);
    assert(event_count == ++events && last_event == APP_SPEECH_LISTEN && event_route == route);
}

static void vad_tests(void)
{
    unsigned before = notified;
    int events = event_count;
    detection = ESP_MN_STATE_DETECTING;
    app_speech_set_mode(APP_SPEECH_COMMAND);
    input_frames(12, 0);
    input_frames(1, 21000);
    input_frames(180, 0);
    assert(notified == before && event_count == events + 1 && last_event == APP_SPEECH_TIMEOUT);
    assert(!app_speech_thinking());
    app_speech_set_mode(APP_SPEECH_COMMAND);
    input_frames(170, 245);
    assert(notified == before + 1 && event_count == events + 1);
    cloud_answer = APP_SPEECH_PAUSE;
    run_recognition(captured->cloud);
    capture_step(captured);
    assert(uploaded_samples == 80000 && event_count == events + 2);
    assert(last_event == APP_SPEECH_PAUSE && !event_clip);
}

static void missing_worker_test(void)
{
    int events = event_count;
    for (int failure = 0; failure < 4; ++failure) {
        worker_fail = failure == 0;
        fail_nth_alloc = failure; // Context, microphone PCM or worker PCM.
        captured->cloud = speech_cloud_open(connected, recognize, &requested, hooks.partial);
        assert(!captured->cloud);
        worker_fail = false;
        fail_nth_alloc = 0;

        // Losing connectivity after the first sample cannot authorize recording.
        online = true;
        detection = ESP_MN_STATE_DETECTING;
        result.command_id[0] = APP_SPEECH_RECORD;
        unsigned route = app_speech_set_mode(APP_SPEECH_COMMAND);
        capture_step(captured);
        assert(event_count == events);
        online = false;
        detection = ESP_MN_STATE_DETECTED;
        capture_step(captured);
        assert(event_count == ++events && event_route == route && !event_clip);
        assert(last_event == APP_SPEECH_TIMEOUT);

        // A fresh, explicitly offline turn can still use the local recorder.
        app_speech_set_mode(APP_SPEECH_COMMAND);
        capture_step(captured);
        assert(event_count == ++events && last_event == APP_SPEECH_RECORD);
        online = true;
        app_speech_set_mode(APP_SPEECH_COMMAND);
        capture_step(captured);
        assert(event_count == ++events && last_event == APP_SPEECH_TIMEOUT);
        result.command_id[0] = APP_SPEECH_MUSIC;
        app_speech_set_mode(APP_SPEECH_COMMAND);
        capture_step(captured);
        assert(event_count == ++events && last_event == APP_SPEECH_MUSIC);
    }
    online = false;
}

static void soft_voice_tests(void)
{
    online = true;
    unsigned before = notified;
    int events = event_count;
    detection = ESP_MN_STATE_DETECTING;
    unsigned route = app_speech_set_mode(APP_SPEECH_COMMAND);
    expected_voice = 108;
    input_frames(16, 0);
    input_frames(10, expected_voice);
    input_frames(19, 0); // less than 640 ms after a soft, short fragment
    assert(notified == before);
    input_frames(3, expected_voice);
    input_frames(17, 0);
    assert(notified == before + 1);
    cloud_answer = APP_SPEECH_MUSIC;
    run_recognition(captured->cloud);
    capture_step(captured);
    assert(event_count == ++events && event_route == route && last_event == APP_SPEECH_MUSIC);

    // Constant ambient hiss with the same amplitude should not start a request.
    app_speech_set_mode(APP_SPEECH_COMMAND);
    input_frames(170, 108);
    assert(notified == before + 1 && event_count == ++events && last_event == APP_SPEECH_TIMEOUT);
    expected_voice = 245;
    app_speech_set_mode(APP_SPEECH_COMMAND);
    input_frames(14, 0);
    for (int i=0; i<6; i++) {
        input_frames(1, 600);
        input_frames(10, 0);
    }
    input_frames(100, 0);
    assert(notified == before + 1 && event_count == ++events && last_event == APP_SPEECH_TIMEOUT);
}

static void prompt_tail_tests(void)
{
    int16_t drain[400] = {0};
    for (int i=0; i<4; i++) app_speech_playback(drain,400);
    app_speech_set_mode(APP_SPEECH_COMMAND);
    input_frames(4, 0);
    input_frames(8, 245);
    input_frames(24, 0);
    assert(app_speech_thinking());
    run_recognition(captured->cloud);
    capture_step(captured);
    // Keep the onset after a drained prompt. A non-silent interruption
    // continues to use the full private-recording guard (privacy_tests).
    assert(uploaded_samples == 12 * 512 - 2000 + PADDING);
    drain[0]=1234;
    app_speech_playback(drain,400);
    speak_command();
    run_recognition(captured->cloud);
    capture_step(captured);
    assert(uploaded_samples == 10 * 512 - FLUSH_SAMPLES + PADDING);
}

#include "test_partial.c"

static void cloud_tests(void)
{
    read_error = 0;
    result.num = 1;
    result.command_id[0] = APP_SPEECH_MUSIC;
    detection = ESP_MN_STATE_DETECTED;
    missing_worker_test();
    assert(!app_speech_thinking());
    captured->cloud = speech_cloud_open(connected, recognize, &requested, hooks.partial);
    assert(captured->cloud);
    app_speech_set_mode(APP_SPEECH_COMMAND);
    capture_step(captured);
    assert(last_event == APP_SPEECH_MUSIC && !event_clip && !notified);
    cloud_route_tests();
    agent_action_tests();
    privacy_tests();
    overlapping_question_test();
    cancel_queued_question_test();
    worker_timeout_test();
    replace_command_test();
    record_fallback_tests();
    streaming_question_test();
    heard_question_tests();
    vad_tests();
    soft_voice_tests();
    prompt_tail_tests();
    partial_tests();
    global_wake_tests();
    wake_gate_tests();
    free(captured->cloud->job.samples);
    free(captured->cloud->samples);
    free(captured->cloud);
}
