// SPDX-License-Identifier: Apache-2.0
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_wn_models.h"
#include "../app_speech.c"
#include "../speech_models.c"
#include "../speech_cloud.c"
#include "../speech_echo.c"

static speech_t *captured;
static int last_event, event_count, pcm_count, reads, wake_calls, command_calls, closes;
static int mode_during_read = -1, mode_during_detect = -1;
static bool disable_during_wake, toggle_during_read;
static int mic_open_error, task_error, read_error;
static int samples_read;
static bool mic_missing, fail_alloc, mapping_error, command_missing, reject_phrase;
static int fail_nth_alloc;
static esp_mn_results_t result = {.num = 1, .command_id = {3}};
static esp_mn_state_t detection = ESP_MN_STATE_DETECTED;
static bool wake_match;
static unsigned inferences, resets;
static esp_mn_results_t wake_result = {.num = 1, .command_id = {APP_SPEECH_WAKE}, .prob = {.94f}};
static esp_mn_error_t word_errors;
static const char *vocab;

static unsigned event_route, event_clip;
static bool online, worker_fail;
static TickType_t playback_tick;
TickType_t xTaskGetTickCount(void) { return playback_tick; }
static int test_level;
static unsigned notified;
static bool connected(void) { return online; }
static int recognize(const int16_t *, size_t, unsigned *);
static void event_cb(int command, unsigned route, unsigned clip)
{
    event_clip = clip;
    event_route = route;
    last_event = command;
    ++event_count;
}

static void pcm_cb(const int16_t *samples, size_t count)
{
    assert(count == 320 && samples[0] == 73);
    ++pcm_count;
}

void *heap_caps_aligned_calloc(size_t alignment, size_t count, size_t size, unsigned flags)
{
    assert(alignment == 16 && count == 1 && (flags & MALLOC_CAP_8BIT));
    if (fail_nth_alloc && --fail_nth_alloc == 0) return NULL;
    return fail_alloc ? NULL : calloc(count, size);
}
void *bsp_audio_codec_microphone_init(void) { return mic_missing ? NULL : &reads; }

int esp_codec_dev_open(void *mic, esp_codec_dev_sample_info_t *format)
{
    assert(mic == &reads && format->channel == 1 && format->bits_per_sample == 16);
    assert(format->sample_rate == 16000);
    return mic_open_error;
}
int esp_codec_dev_set_in_gain(void *mic, float gain) { assert(mic && gain == 30.0f); return ESP_OK; }
int esp_codec_dev_close(void *mic) { assert(mic); ++closes; return ESP_OK; }

int esp_codec_dev_read(void *mic, void *data, int len)
{
    assert(mic && data && len > 0);
    ++reads;
    if (toggle_during_read) {
        app_speech_allow_wake(false);
        app_speech_allow_wake(true);
        toggle_during_read = false;
    }
    samples_read = len / 2;
    if (mode_during_read >= 0) {
        app_speech_set_mode(mode_during_read);
        mode_during_read = -1;
    }
    for (int i = 0; i < samples_read; ++i) {
        ((int16_t *)data)[i] = (i % 2 ? test_level : -test_level);
    }
    ((int16_t *)data)[0] = 73;
    return read_error;
}

void vTaskDelay(int ms) { assert(ms > 0); }
int xTaskCreatePinnedToCore(void (*work)(void *), const char *s, int n, void *arg, int p, TaskHandle_t *h, int cpu)
{
    if (h) {
        assert(work && s && n >= 12 * 1024 && p > 0 && cpu == 0);
        if (worker_fail) return 0;
        *h = arg;
        return pdPASS;
    }
    assert(work && s && n > 4000 && arg && p > 0 && !h && cpu == 1);
    if (task_error) return 0;
    captured = arg;
    return pdPASS;
}

static int command_chunk = 512;
static int command_samples(model_iface_data_t *m) { assert(m); return command_chunk; }
static int rate(model_iface_data_t *m) { assert(m); return 16000; }
static void clean(model_iface_data_t *m) { assert(m); ++resets; }
static model_iface_data_t *new_command(const char *name, int ms)
{
    assert(name && ms == 8000);
    return command_missing ? NULL : (model_iface_data_t *)&command_calls;
}
static esp_mn_state_t command_detect(model_iface_data_t *m, int16_t *samples)
{
    assert(m && samples && ((uintptr_t)samples % 16)==0);
    ++inferences;
    if (speech_wake_gate() & 1u) {
        ++wake_calls;
        if (disable_during_wake) {
            disable_during_wake = false;
            app_speech_allow_wake(false);
        }
    }
    if (wake_match) return ESP_MN_STATE_DETECTED;
    if ((captured->route & MODE_MASK) == APP_SPEECH_COMMAND) ++command_calls;
    if (mode_during_detect >= 0) {
        app_speech_set_mode(mode_during_detect);
        mode_during_detect = -1;
    }
    return detection;
}
static esp_mn_results_t *results(model_iface_data_t *m)
{
    assert(m);
    return wake_match ? &wake_result : &result;
}
static unsigned threshold_changes;
static float threshold;
static int set_threshold(model_iface_data_t *m, float value)
{
    assert(m && value > 0 && value < 1);
    ++threshold_changes;
    threshold = value;
    return -2; // The native implementation does not return an ESP error code.
}
static int wake_samples(model_iface_data_t *m) { assert(m); return 480; }
static model_iface_data_t *new_wake(const void *name, det_mode_t mode)
{
    assert(name && mode == DET_MODE_95);
    return (model_iface_data_t *)&wake_calls;
}
static unsigned native_calls;
static bool native_hit;
static wakenet_state_t wake_detect(model_iface_data_t *m, int16_t *samples)
{
    assert(m && samples && (uintptr_t)samples % 16 == 0);
    ++native_calls;
    return native_hit ? WAKENET_DETECTED : WAKENET_NO_DETECT;
}
static void unsupported_wake_clean(model_iface_data_t *m)
{
    (void)m;
    assert(!"S31 WakeNet9 clean crashes on this model");
}
static bool tuned;
static int native_threshold(model_iface_data_t *model, float value, int index)
{
    assert(model && value >= .60f && value <= .75f && index == 1);
    tuned = true;
    return 1;
}
static const esp_wn_iface_t wn_api = {.set_det_threshold = native_threshold, .create = new_wake, .destroy = clean,
    .get_samp_rate = rate, .get_samp_chunksize = wake_samples, .detect = wake_detect, .clean = unsupported_wake_clean};
const esp_wn_iface_t *esp_wn_handle_from_name(const char *name) { assert(strstr(name, "xiaotexiaote")); return &wn_api; }
static esp_mn_iface_t mn_api = {.create = new_command, .destroy = clean, .get_samp_rate = rate,
    .get_samp_chunksize = command_samples, .detect = command_detect, .set_det_threshold = set_threshold, .get_results = results, .clean = clean};

esp_mn_iface_t *esp_mn_handle_from_name(char *name) { assert(strstr(name, "mn7_cn")); return &mn_api; }
esp_err_t esp_mn_commands_alloc(const esp_mn_iface_t *api, model_iface_data_t *m)
{
    assert(api == &mn_api && m); return ESP_OK;
}
esp_err_t esp_mn_commands_free(void) { return ESP_OK; }
static unsigned phrases, wake_phrases;
esp_err_t esp_mn_commands_add(int command, const char *phrase)
{
    if (reject_phrase) return ESP_ERR_INVALID_ARG;
    if (command == 30) {
        assert(!strcmp(phrase, "xiao te xiao te"));
        wake_phrases |= 1;
    } else if (command == APP_SPEECH_WAKE) {
        assert(!strcmp(phrase, "ni hao xiao te"));
        wake_phrases |= 2;
    } else {
        assert(command >= APP_SPEECH_VIDEO && command <= APP_SPEECH_REPEAT);
    }
    char text[64];
    assert(strlen(phrase) < sizeof(text));
    strcpy(text, phrase);
    for (char *s = strtok(text, " "); s; s = strtok(NULL, " ")) {
        char token[80];
        snprintf(token, sizeof(token), "▁%s\t", s);
        if (!strstr(vocab, token)) fprintf(stderr, "Unknown MultiNet token %s\n", s);
        assert(strstr(vocab, token));
    }
    if (command != 30) phrases |= 1U << command;
    return ESP_OK;
}
esp_mn_error_t *esp_mn_commands_update(void) { return word_errors.num ? &word_errors : NULL; }

static uint8_t mock_image[1024];
static esp_partition_t mock_partition = {.size = sizeof(mock_image)};
static srmodel_list_t mock_list;
static bool no_partition;
const esp_partition_t *esp_partition_find_first(int type, int subtype, const char *name)
{
    assert(type == ESP_PARTITION_TYPE_DATA && subtype == ESP_PARTITION_SUBTYPE_ANY);
    assert(!strcmp(name, "model"));
    return no_partition ? NULL : &mock_partition;
}
int esp_partition_mmap(const esp_partition_t *p, size_t off, size_t n, int mode, const void **out, int *handle)
{
    assert(p == &mock_partition && !off && n == p->size && mode == ESP_PARTITION_MMAP_DATA);
    if (mapping_error) return ESP_FAIL;
    *out = mock_image; *handle = 88; return ESP_OK;
}
void esp_partition_munmap(int handle) { assert(handle == 88); }
srmodel_list_t *srmodel_load(const void *data) { assert(data == mock_image); return &mock_list; }
char *esp_srmodel_filter(srmodel_list_t *models, const char *one, const char *two)
{
    assert(models == &mock_list && one && two);
    if (!strcmp(one, ESP_WN_PREFIX)) {
        assert(!strcmp(two, "xiaotexiaote"));
        return "wn9_xiaotexiaote_tts2";
    }
    assert(!strcmp(one, ESP_MN_PREFIX) && !strcmp(two, ESP_MN_CHINESE));
    return "mn7_cn";
}
void esp_srmodel_deinit(srmodel_list_t *list) { assert(list == &mock_list); }

static void partial_cb(const int16_t *, size_t, unsigned, bool);

static void startup_test(void)
{
    app_speech_set_cloud(connected, recognize);
    app_speech_set_partial(partial_cb);
    assert(app_speech_start(NULL, pcm_cb) == ESP_ERR_INVALID_ARG);
    assert(app_speech_start(event_cb, NULL) == ESP_ERR_INVALID_ARG);
    fail_alloc = true;
    assert(app_speech_start(event_cb, pcm_cb) == ESP_ERR_NO_MEM);
    fail_alloc = false;
    mic_missing = true;
    assert(app_speech_start(event_cb, pcm_cb) != ESP_OK);
    mic_missing = false;
    mic_open_error = ESP_FAIL;
    assert(app_speech_start(event_cb, pcm_cb) != ESP_OK);
    mic_open_error = 0;
    task_error = 1;
    assert(app_speech_start(event_cb, pcm_cb) == ESP_ERR_NO_MEM && closes > 0);
    task_error = 0;
    assert(app_speech_start(event_cb, pcm_cb) == ESP_OK && captured);
    assert(app_speech_start(event_cb, pcm_cb) == ESP_ERR_INVALID_STATE);
    app_speech_set_partial(NULL); // Registration is locked after startup.
}

static void models_test(void)
{
    no_partition = true;
    assert(!speech_models_open());
    no_partition = false;
    mapping_error = true;
    assert(!speech_models_open());
    mapping_error = false;
    assert(!speech_models_open());
    memset(mock_image, 0xff, sizeof(mock_image));
    assert(!speech_models_open());
    memset(mock_image, 0, sizeof(mock_image));
    mock_image[0] = 3;
    for (int i = 0; i < 3; ++i) {
        uint8_t *p = mock_image + 4 + i * 76;
        strcpy((char *)p, i == 0 ? "wn9_xiaotexiaote_tts2" : (i == 1 ? "mn7_cn" : "fst"));
        p[32] = 1;
        strcpy((char *)p + 36, "index");
        p[68] = 232 + i; p[72] = 1;
    }
    mock_image[73] = 8;
    assert(!speech_models_open());
    mock_image[73] = 0;
    command_missing = true;
    assert(!speech_models_open());
    command_missing = false;
    command_chunk = SPEECH_CAPACITY + 1;
    assert(!speech_models_open());
    command_chunk = 512;
    reject_phrase = true;
    assert(!speech_models_open());
    reject_phrase = false;
    word_errors.num = 2;
    assert(!speech_models_open());
    word_errors.num = 0;
    phrases = wake_phrases = 0;
    captured->models = speech_models_open();
    assert(captured->models && wake_phrases == 3 && phrases == 0xffe);
}

static void capture_test(void)
{
    capture_step(captured);
    assert(event_count == 0);
    app_speech_set_mode(1);
    capture_step(captured);
    assert(last_event == 12);
    app_speech_set_mode(3);
    capture_step(captured);
    assert(pcm_count == 1 && !wake_calls && !command_calls);
    mode_during_read = 2;
    capture_step(captured);
    app_speech_set_mode(-1);
    app_speech_set_mode(4);
    capture_step(captured);
    assert(pcm_count == 1 && !wake_calls && !command_calls);
    read_error = 1;
    app_speech_set_mode(3);
    capture_step(captured);
    assert(pcm_count == 1);
    read_error = 0;
}

static void recognize_test(void)
{
    unsigned previous = app_speech_set_mode(0);
    unsigned listen = app_speech_set_mode(0);
    assert(listen != previous);
    test_level = 108;
    capture_step(captured); // Ordinary "music" cannot run in passive mode.
    assert(wake_calls == 1 && event_count == 1);
    wake_match = true;
    capture_step(captured);
    assert(last_event == 1 && wake_calls == 2 && event_route == listen);
    wake_match = false;
    assert(app_speech_set_mode(0) != event_route);
    app_speech_set_mode(1);
    detection = ESP_MN_STATE_DETECTING;
    capture_step(captured);
    assert(event_count == 2);
    detection = ESP_MN_STATE_DETECTED;
    capture_step(captured);
    assert(last_event == 3 && command_calls == 2);
    capture_step(captured);
    assert(inferences == 5); // Only one decoder pass for each block, including commands.
    app_speech_set_mode(1);
    mode_during_detect = 3;
    capture_step(captured);
    assert(event_count == 3);
    capture_step(captured);
    assert(pcm_count == 2);
    app_speech_set_mode(1);
    detection = ESP_MN_STATE_TIMEOUT;
    capture_step(captured);
    assert(last_event == 12 && event_count == 4);
    app_speech_set_mode(1);
    detection = ESP_MN_STATE_DETECTED;
    result.command_id[0] = 99;
    capture_step(captured);
    assert(event_count == 5 && last_event == 12);
    app_speech_set_mode(1);
    result.num = 0;
    capture_step(captured);
    assert(last_event == 12 && event_count == 6);
    app_speech_set_mode(1);
    read_error = 1;
    capture_step(captured);
    assert(last_event == 12 && event_count == 7);
}

static void wake_scores(void)
{
    speech_models_t *models = captured->models;
    _Alignas(16) int16_t in[SPEECH_CAPACITY] = {0};
    detection = ESP_MN_STATE_DETECTED;
    wake_match = true;
    speech_models_detect(models, APP_SPEECH_COMMAND, in);
    unsigned changes = threshold_changes;
    wake_result.command_id[0] = 30;
    wake_result.prob[0] = .035f;
    assert(!speech_models_detect(models, APP_SPEECH_PASSIVE, in));
    assert(threshold > .035f && threshold <= .08f);
    wake_result.prob[0] = .08f;
    assert(speech_models_detect(models, APP_SPEECH_PASSIVE, in) == APP_SPEECH_WAKE);
    assert(threshold_changes == changes + 1);
    assert(!speech_models_detect(models, APP_SPEECH_COMMAND, in));
    assert(threshold > .135f && threshold < .136f);
    wake_result.prob[0] = .45f;
    assert(speech_models_detect(models, APP_SPEECH_COMMAND, in) == APP_SPEECH_WAKE);
    assert(threshold_changes == changes + 2);
    wake_result.command_id[0] = APP_SPEECH_WAKE;
    wake_result.prob[0] = .012f; // Similar greeting without the name.
    assert(!speech_models_detect(models, APP_SPEECH_PASSIVE, in));
    wake_result.prob[0] = .082f; // A different name in a wider search.
    assert(!speech_models_detect(models, APP_SPEECH_PASSIVE, in));
    wake_result.prob[0] = .094f;
    assert(speech_models_detect(models, APP_SPEECH_PASSIVE, in) == APP_SPEECH_WAKE);
    assert(threshold_changes == changes + 3);
    wake_result.prob[0] = .94f;
    wake_match = false;
}

static void native_wake_test(void)
{
    _Alignas(16) int16_t in[SPEECH_CAPACITY] = {0};
    speech_models_t *models = captured->models;
    assert(tuned);
    detection = ESP_MN_STATE_DETECTING;
    memset(&result.raw_string, 0, sizeof result.raw_string);
    speech_models_reset(models);
    native_calls = 0;
    for (int i=0; i<15; ++i) assert(!speech_models_detect(models, APP_SPEECH_PASSIVE, in));
    assert(native_calls == 16); // 15 MultiNet frames are exactly 16 WakeNet frames.
    for (int i=0; i<15; ++i) {
        detection = i==6 ? ESP_MN_STATE_TIMEOUT : ESP_MN_STATE_DETECTING;
        assert(!speech_models_detect(models, APP_SPEECH_PASSIVE, in));
    }
    assert(native_calls == 32); // A MultiNet timeout must not truncate WakeNet audio.
    native_hit = true;
    assert(speech_models_detect(models, APP_SPEECH_PASSIVE, in) == APP_SPEECH_WAKE);
    assert(!speech_models_detect(models, APP_SPEECH_COMMAND, in));
    assert(native_calls == 33);
    native_hit = false;
}

static void phoneme_tests(void)
{
    static const char *const positives[] = {
        " xiao te xiao te", "ni hao xiao te ", "ni  hao xiao te",
    };
    static const char *const negatives[] = {
        "", "xiao te", "xiao te xiao", "ni hao", "ni hao xiao ming",
        "xiao te zai shui", "xiao te xiao xin", "xiao xiong xiao xiong", "ni hao xiao xiong", "ni hao xiao te mao",
    };
    _Alignas(16) int16_t in[SPEECH_CAPACITY] = {0};
    detection = ESP_MN_STATE_DETECTING;
    wake_match = false;
    for (size_t i=0; i<sizeof(negatives)/sizeof(*negatives); ++i) {
        strcpy(result.raw_string, negatives[i]);
        assert(!speech_models_detect(captured->models, APP_SPEECH_PASSIVE, in));
    }
    // A complete intermediate hypothesis can still be the start of a longer word.
    strcpy(result.raw_string, "ni hao xiao te");
    for (unsigned i=0; i<4; ++i) assert(!speech_models_detect(captured->models, APP_SPEECH_PASSIVE, in));
    strcpy(result.raw_string, "ni hao xiao te mao");
    for (unsigned i=0; i<6; ++i) assert(!speech_models_detect(captured->models, APP_SPEECH_PASSIVE, in));
    strcpy(result.raw_string, "xiao te xiao te");
    for (unsigned i=0; i<4; ++i) assert(!speech_models_detect(captured->models, APP_SPEECH_PASSIVE, in));
    speech_models_reset(captured->models);
    for (size_t i=0; i<sizeof(positives)/sizeof(*positives); ++i) {
        strcpy(result.raw_string, positives[i]);
        assert(!speech_models_detect(captured->models, APP_SPEECH_COMMAND, in));
        for (unsigned j=0; j<4; ++j) {
            assert(!speech_models_detect(captured->models, APP_SPEECH_PASSIVE, in));
        }
        assert(speech_models_detect(captured->models, APP_SPEECH_PASSIVE, in) == APP_SPEECH_WAKE);
    }
    // A competing four-syllable ending can precede a high-scoring graph
    // detection. It must veto only this phrase, not the next utterance.
    strcpy(result.raw_string, " ni hao xiao xing");
    assert(!speech_models_detect(captured->models, APP_SPEECH_PASSIVE, in));
    detection = ESP_MN_STATE_DETECTED;
    wake_result.prob[0] = .159f;
    wake_match = true;
    assert(!speech_models_detect(captured->models, APP_SPEECH_PASSIVE, in));
    assert(speech_models_detect(captured->models, APP_SPEECH_PASSIVE, in) == APP_SPEECH_WAKE);
    strcpy(wake_result.raw_string, "ni hao xiao ming");
    assert(!speech_models_detect(captured->models, APP_SPEECH_PASSIVE, in));
    wake_result.raw_string[0] = 0;
    wake_result.prob[0] = .94f;
    wake_match = false;
    detection = ESP_MN_STATE_DETECTING;
    memset(result.raw_string, 'x', sizeof result.raw_string);
    assert(!speech_models_detect(captured->models, APP_SPEECH_PASSIVE, in));
    memset(result.raw_string, 0, sizeof result.raw_string);
    detection = ESP_MN_STATE_DETECTED;
    wake_match = false;
}

static void passive_tests(void)
{
    read_error = 0;
    test_level = 0;
    app_speech_set_mode(APP_SPEECH_PASSIVE);
    unsigned start = inferences;
    for (unsigned i=0; i<52; ++i) capture_step(captured);
    assert(inferences == start+16); // Prime once, then pause in a quiet room.
    for (unsigned i=0; i<64; ++i) capture_step(captured);
    assert(inferences == start+16);
    int events = event_count;
    app_speech_set_mode(APP_SPEECH_MUTED);
    capture_step(captured);
    assert(captured->wake_used == SPEECH_BLOCK);
    read_error = 1;
    capture_step(captured);
    assert(!captured->wake_used && !captured->wake_tail);
    read_error = 0;
    app_speech_set_mode(APP_SPEECH_PASSIVE);
    test_level = 210;
    for (int id=APP_SPEECH_VIDEO; id<=APP_SPEECH_REPEAT; ++id) {
        result = (esp_mn_results_t){.num=2, .command_id={id,APP_SPEECH_WAKE}, .prob={.95f,.93f}};
        capture_step(captured);
        assert(event_count == events); // Never wake on a runner-up or execute the top command.
    }
    unsigned before = resets;
    detection = ESP_MN_STATE_TIMEOUT;
    capture_step(captured);
    assert(event_count == events && resets == before+1);
    detection = ESP_MN_STATE_DETECTED;
    wake_match = true;
    wake_result.prob[0] = .04f;
    capture_step(captured);
    assert(event_count == events);
    // A strong greeting wins after a rejected weak match.
    wake_result.prob[0] = .225f;
    capture_step(captured);
    assert(last_event == APP_SPEECH_WAKE && event_count == events+1);
    wake_result.prob[0] = .94f;
    wake_match = false;
    result = (esp_mn_results_t){.num=1, .command_id={APP_SPEECH_MUSIC}};
}

#include "test_cloud.c"

static unsigned play_reference(int16_t magnitude)
{
    int16_t pcm[400]; // Same 25 ms quantum as the speaker worker.
    for (int i = 0; i < 400; ++i) pcm[i] = i % 2 ? magnitude : -magnitude;
    playback_tick += pdMS_TO_TICKS(25);
    app_speech_playback(pcm, 400);
    return app_speech_voice_level();
}

static void voice_level_tests(void)
{
    playback_tick += pdMS_TO_TICKS(200); // Previous echo fixture has stopped.
    assert(!app_speech_voice_level());
    assert(!play_reference(10));
    unsigned soft = play_reference(300);
    unsigned normal = play_reference(1800);
    unsigned loud = play_reference(8500);
    assert(soft > 0 && soft < normal && normal < loud && loud <= 100);
    unsigned falling = play_reference(400);
    assert(falling < loud && falling > soft);
    for (int i = 0; i < 4; ++i) play_reference(0);
    assert(!app_speech_voice_level());

    // A pause or interrupted stream can stop callbacks without a silence tail.
    playback_tick = UINT32_MAX - 44;
    int16_t peak = INT16_MIN;
    app_speech_playback(&peak, 1);
    assert(app_speech_voice_level() == 100);
    playback_tick += pdMS_TO_TICKS(65);
    assert(app_speech_voice_level() > 0 && app_speech_voice_level() < 100);
    playback_tick += pdMS_TO_TICKS(85);
    assert(!app_speech_voice_level() && play_reference(300) == soft);

    // A contested echo snapshot must not block the meter, overwrite the
    // reference history or require the renderer to acquire the echo lock.
    assert(!atomic_flag_test_and_set(&busy));
    unsigned seq = speaker.sequence;
    assert(play_reference(8500) == loud && speaker.sequence == seq);
    atomic_flag_clear(&busy);
    playback_tick += pdMS_TO_TICKS(200);
    assert(!app_speech_voice_level());
}

static void echo_tests(void)
{
    speech_echo_t echo = {0};
    int16_t speaker[4800];
    int16_t mic[480];
    unsigned rng = 123;
    for (size_t i=0;i<4800;i++) {
        rng=rng*1664525U+1013904223U;
        speaker[i] = (int16_t)((int)(rng >> 17)-16384);
    }
    app_speech_playback(NULL, 12);
    app_speech_playback(speaker, 0);
    for (int i=0;i<480;i++) mic[i]=speaker[i];
    speech_echo_filter(&echo, mic, 480);
    assert(!memcmp(mic, speaker, sizeof(mic)));
    for (int i=0;i<12;i++) app_speech_playback(&speaker[400*i],400);
    // Delayed, inverted loudspeaker with a gain change and a DC offset.
    for (int i=0;i<480;i++) mic[i]=-speaker[3301+i]/2+117;
    speech_echo_filter(&echo, mic, 480);
    for (int i=0;i<480;i++) assert(abs(mic[i])<200);
    // Near-end speech overlaps the speaker, so preserve the independent component.
    for (int i=0;i<480;i++) mic[i]=speaker[3788+i]/2+speaker[i]/5;
    speech_echo_filter(&echo, mic, 480);
    unsigned residual=0;
    for (int i=0;i<480;i++) residual += abs(mic[i]-speaker[i]/5);
    assert(residual < 480*400);
    for (int i=0;i<12;i++) {
        memset(mic, 0, sizeof(mic));
        speech_echo_filter(&echo, mic, 480);
    }
    memcpy(mic, &speaker[3301], sizeof(mic));
    speech_echo_filter(&echo, mic, 480);
    assert(!memcmp(mic, &speaker[3301], sizeof(mic)));
}

static bool contains_model(const uint8_t *image, const char *target)
{
    size_t offset = 4;
    for (uint32_t i = 0; i < read_u32(image); ++i) {
        const char *name = (const char *)(image + offset);
        if (!strcmp(name, target)) {
            return true;
        }
        offset += MODEL_RECORD;
        offset += read_u32(image + offset - 4) * FILE_RECORD;
    }
    return false;
}

int main(int argc, char **argv)
{
    assert(argc == 3);
    FILE *pack = fopen(argv[2], "rb");
    assert(pack);
    assert(!fseek(pack, 0, SEEK_END));
    long length = ftell(pack);
    assert(length > 0);
    rewind(pack);
    uint8_t *image = malloc((size_t)length);
    assert(image && fread(image, 1, (size_t)length, pack) == (size_t)length);
    assert(valid_image(image, (size_t)length));
    assert(contains_model(image, "mn7_cn"));
    assert(contains_model(image, "wn9_xiaotexiaote_tts2"));
    assert(!valid_image(image, (size_t)(length - 1)));
    assert(!valid_image(image, 1));
    free(image);
    fclose(pack);
    static char contents[32768];
    FILE *f = fopen(argv[1], "rb");
    assert(f);
    assert(fread(contents, 1, sizeof(contents) - 1, f) > 0);
    assert(feof(f));
    fclose(f);
    vocab = contents;
    startup_test();
    capture_test();
    models_test();
    recognize_test();
    passive_tests();
    wake_scores();
    native_wake_test();
    phoneme_tests();
    cloud_tests();
    echo_tests();
    voice_level_tests();
    release_engines(captured->models);
    free(captured);
    puts("speech tests passed");
    return 0;
}
