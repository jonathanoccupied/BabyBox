#include "app_media.h"
#include "media_core.h"
#include "message_store.h"
#include "media_video.h"
#include "app_media_frames.h"
#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

static void (*worker_fn)(void *);
static void *worker_arg;
static uint8_t queued[96];
static int64_t now_us=1000;
static char timing[256];

int64_t esp_timer_get_time(void) { return now_us; }
void media_info_log(const char *tag, const char *fmt, ...)
{
    assert(tag);
    if (strncmp(fmt,"video ",6)) return;
    va_list args;
    va_start(args, fmt);
    vsnprintf(timing,sizeof timing,fmt,args);
    va_end(args);
}
static bool pending;
static bool reject_post;
static size_t queue_size;
static unsigned samples_out, stage, frames, events, hardware_volume, volume_writes;
static const int16_t *reference_data;
static size_t reference_count;
static bool observer_enabled;

static void reference(const int16_t *data, size_t count)
{
    assert(data && count > 0 && count <= 400 && !reference_count);
    reference_data = data;
    reference_count = count;
}

static int last_event;
static int init_failure;
static int jpeg_case;
static bool nested;
static bool refuse_frame;
static bool fail_storage;
static bool fail_writes;
static unsigned last_token;
static jmp_buf exit_test;
static uint8_t storage[LOG_BYTES];
static const esp_partition_t partition = {.size=sizeof storage};
static uint8_t pcm[4800];
static uint8_t video[FRAME_PREFIX+5];

int xTaskCreate(void (*fn)(void *), const char *name, int stack, void *arg, int priority, void *out)
{
    assert(name && stack && priority && !out);
    if (init_failure == 4) return 0;
    worker_fn = fn;
    worker_arg = arg;
    return pdPASS;
}

QueueHandle_t xQueueCreate(unsigned depth, size_t size)
{
    assert(depth == 1 && size <= sizeof queued);
    queue_size = size;
    return queued;
}

int xQueueOverwrite(QueueHandle_t queue, const void *item)
{
    assert(queue == queued);
    if (reject_post) return 0;
    memcpy(queued, item, queue_size);
    pending = true;
    return pdPASS;
}

int xQueueSend(QueueHandle_t queue, const void *item, unsigned wait)
{
    assert(queue == queued && !wait);
    return pending ? 0 : xQueueOverwrite(queue, item);
}

static uint16_t color(unsigned x, unsigned y)
{
    return (uint16_t)(0xf800u + x + 491u * y);
}

static void check_pixels(const uint16_t *rgb, bool square, bool black)
{
    for (unsigned y = 0; y < 480; y++) {
        for (unsigned x = 0; x < 480; x++) {
            const uint16_t expected = black ? 0 : square ? color(x, y) : color(40 + x / 2, y / 2);
            assert(rgb[480 * y + x] == expected);
        }
    }
}

static void frame(const uint16_t *rgb, unsigned token)
{
    assert(token);
    if (token==131) now_us+=1000;
    check_pixels(rgb, jpeg_case == 9, jpeg_case == 12);
    frames++;
}

static uint16_t *held, *decoder;
static void exchange_frame(uint16_t **pixels, unsigned token)
{
    assert(held && held != *pixels && (!decoder || *pixels == decoder));
    frame(*pixels, token);
    decoder = held;
    held = *pixels;
    *pixels = decoder;
}

static void check_frame_slots(void)
{
    uint16_t a = 1, b = 2, c = 3, d = 4;
    uint16_t *front = &a, *next = &b, *output = &c;
    app_media_frames_t slots = {.back = &d};
    app_media_frames_select(&slots, 7, 100);
    assert(!app_media_frames_take(&slots, &front, 100) && front == &a);
    app_media_frames_publish(&slots, &output, 6, 110);
    assert(output == &c && !slots.ready);
    app_media_frames_publish(&slots, &output, 7, 121);
    assert(output == &d && front == &a && slots.back == &c);
    uint16_t *missing = NULL;
    assert(!app_media_frames_take(&slots, &missing, 130) && slots.ready);
    assert(!app_media_frames_take(&slots, NULL, 140) && slots.ready);
    app_media_frames_publish(&slots, &output, 7, 171);
    assert(output == &c && slots.stats.overwritten == 1 && slots.stats.first_ms == 121);
    assert(app_media_frames_take(&slots, &front, 176) && front == &d && slots.back == &a);
    assert(!app_media_frames_take(&slots, &front, 180));
    *output = 42; // A failed decode must not affect the visible frame.
    assert(*front == 4 && !app_media_frames_take(&slots, &front, 226));
    app_media_frames_publish(&slots, &output, 7, 273);
    assert(app_media_frames_take(&slots, &next, 280) && next == &c && *front == 4);
    assert(slots.stats.max_gap_ms == 102 && slots.stats.max_ui_gap_ms == 104);
    assert(slots.stats.received == 3 && slots.stats.displayed == 2);
    app_media_frames_publish(&slots, &output, 7, 330);
    app_media_frames_select(&slots, 8, 331);
    assert(!app_media_frames_take(&slots, &front, 332));
    app_media_frames_publish(&slots, &output, 7, 335);
    assert(!slots.ready && slots.stats.received == 0 && front == &d && next == &c);
    app_media_frames_publish(&slots, &output, 8, 336);
    assert(app_media_frames_take(&slots, &front, 337) && front == &b && *next == 42);
    assert(slots.stats.first_ms - slots.stats.selected_ms == 5);
    slots.active = false;
    app_media_frames_publish(&slots, &output, 8, 350);
    assert(!slots.ready && *front == 2);
    slots = (app_media_frames_t){.active = true, .token = 9};
    app_media_frames_publish(&slots, &output, 9, 360);
    assert(!slots.ready && !slots.back && *front == 2);
}

static void event(int kind, unsigned token)
{
    last_event = kind;
    last_token = token;
    events++;
    if (kind == APP_MEDIA_FINISH_REQUEST) app_media_finish();
}

#include "test_streams.h"
#include "test_recordings.h"

static unsigned pause_events;
static bool in_client;
static void observe_pause(bool paused)
{
    // Clip 109 is later cancelled during pause, with no intervening resume.
    static const unsigned expected[] = {109, 109, 109, 128, 128, 131, 131};
    static const bool state[] = {true, false, true, true, false, true, false};
    assert(observer_enabled && connected && !in_client && cursor);
    assert(pause_events < sizeof expected / sizeof *expected);
    assert(clip_id == expected[pause_events] && paused == state[pause_events]);
    pause_events++;
}

static void drive_client(unsigned wait)
{
    static int16_t voices[SAMPLE_RATE/4];
    switch (++stage) {
    case 1:
        assert(wait == portMAX_DELAY);
        assert(app_media_play(pcm, sizeof pcm, false, 10));
        app_media_pause(true);
        assert(app_media_set_volume(1)); // Must not overwrite the pending player command.
        break;
    case 2:
        assert(app_media_volume() == 1 && hardware_volume == 1);
        assert(wait == 20 && !samples_out && !app_media_position_ms(10));
        app_media_pause(false);
        break;
    case 3:
        assert(last_event == APP_MEDIA_DONE && last_token == 10);
        assert(app_media_position_ms(10)==sizeof pcm/32);
        assert(app_media_volume() == 56 && hardware_volume == 56);
        assert(samples_out == sizeof pcm / 2 + SAMPLE_RATE / 10);
        assert(app_media_play(video, sizeof video, true, 20));
        assert(!app_media_position_ms(10) && !app_media_position_ms(20));
        break;
    case 4:
        assert(last_event == APP_MEDIA_DONE && last_token == 20 && frames == 1);
        assert(app_media_play(pcm, sizeof pcm, false, 30));
        break;
    case 5:
        assert(events == 2); // stop from codec write cancelled token 30
        app_media_record(40);
        break;
    case 6:
        app_media_pcm(voices, SAMPLE_RATE / 4);
        app_media_finish();
        break;
    case 7:
        assert(last_event == APP_MEDIA_EMPTY && last_token == 40);
        assert(!app_media_message_count());
        app_media_record(50);
        break;
    case 8:
        for (size_t i = 0; i < SAMPLE_RATE/4; i++) voices[i] = (i & 1) ? 4096 : -4096;
        app_media_pcm(voices, SAMPLE_RATE / 4);
        memset(voices, 0, sizeof voices);
        for (int i = 0; i < 7; i++) app_media_pcm(voices, SAMPLE_RATE / 4);
        assert(last_event == APP_MEDIA_FINISH_REQUEST && last_token == 50);
        break;
    case 9:
        assert(last_event == APP_MEDIA_SAVED && app_media_message_count() == 1);
        assert(app_media_message_info(0,&duration_ms,peaks) && duration_ms==500);
        for (int i=0;i<48;i++) assert(i<24 ? peaks[i]>30 && peaks[i]<35 : peaks[i]==0);
        assert(!app_media_message(1, 60));
        assert(app_media_message(0, 60));
        break;
    case 10:
        assert(last_event == APP_MEDIA_DONE && last_token == 60);
        video[0] = 6;
        assert(app_media_play(video, sizeof video, true, 70));
        break;
    case 11:
        assert(last_event == APP_MEDIA_ERROR && last_token == 70);
        app_media_record(80);
        app_media_finish(); // release before lower-priority worker consumes RECORD
        break;
    case 12:
        assert(last_event == APP_MEDIA_EMPTY && last_token == 80);
        fail_writes = true;
        assert(app_media_play(pcm, sizeof pcm, false, 90));
        break;
    case 13:
        assert(last_event == APP_MEDIA_ERROR && last_token == 90);
        fail_writes = false;
        fail_storage = true;
        assert(app_media_message(0, 100));
        break;
    case 14:
        assert(last_event == APP_MEDIA_ERROR && last_token == 100);
        fail_storage = false;
        drive_streams(wait);
        break;
    default: drive_streams(wait);
    }
}

static bool idle_volume_test(void)
{
    static unsigned passes;
    static unsigned before;
    if (passes++ == 0) {
        before = volume_writes;
        assert(!app_media_position_ms(10));
    assert(app_media_volume() == 80 && hardware_volume == 80);
        assert(!app_media_set_volume(0) && !app_media_set_volume(86));
        assert(!app_media_set_volume(UINT32_MAX) && !pending);
        assert(app_media_set_volume(1) && app_media_set_volume(85));
        assert(pending && hardware_volume == 80 && volume_writes == before);
        return true;
    }
    assert(hardware_volume == 85 && app_media_volume() == 85);
    if (passes == 2) {
        assert(volume_writes == before+1 && app_media_set_volume(42)); // injected codec failure
        return true;
    }
    assert(volume_writes == before+2);
    return false;
}

unsigned uxQueueMessagesWaiting(QueueHandle_t queue)
{
    assert(queue == queued);
    return pending;
}

int xQueueReceive(QueueHandle_t queue, void *item, unsigned wait)
{
    assert(queue == queued);
    if (!wait && !pending && !archive_test && stage==2 && samples_out==400) {
        static bool held_once;
        if (!held_once) {
            held_once=true;
            app_media_pause(true);
            return 0;
        }
    }
    if (wait==20 && stage==2 && !archive_test) {
        static unsigned held_ticks;
        assert(app_media_position_ms(10)==25 && samples_out==400);
        if (++held_ticks==3) app_media_pause(false);
        return 0;
    }
    if (!wait && !pending && !archive_test && stage == 2) {
        static unsigned previous;
        assert(samples_out > previous); // Continuous volume updates must not starve audio.
        previous = samples_out;
        assert(app_media_set_volume(50 + samples_out / 400));
    }
    if (wait==20 && stage>=58 && song==PCM_SONG) {
        assert(app_media_position_ms(SONG_TOKEN)==song_start+25);
        app_media_pause(false);
        return 0;
    }
    if (!pending && wait) {
        static unsigned pause_ticks;
        if (wait == 20 && stage == 23 && ++pause_ticks <= 4) {
            assert(pause_events == (observer_enabled ? 1u : 0u));
            reject_post = true;
            assert(!app_media_play(pcm, sizeof pcm, false, 818));
            reject_post = false;
            return 0;
        }
        in_client = true;
        if (archive_test) drive_archive();
        else if (stage || !idle_volume_test()) drive_client(wait);
        in_client = false;
        // The pause wait just expired. STOP was posted after the timeout
        // but before the worker examined the pause request for clip 109.
        if (stage == 29 && pending) return 0;
    }
    if (!pending) return 0;
    pending = false;
    memcpy(item, queued, queue_size);
    return pdTRUE;
}

int esp_codec_dev_write(void *speaker, void *samples, int length)
{
    assert(speaker && samples && length > 0 && !(length & 1));
    if (observer_enabled) {
        assert(reference_data == samples && reference_count * 2 == (size_t)length);
    } else {
        assert(!reference_count);
    }
    reference_count = 0;
    if (archive_test && stage == 2) {
        if (!samples_out) check_info(5,20000,decode_voice(7)); // Direct replay from cold storage.
        uint32_t elapsed = samples_out < MAX_SAMPLES ? samples_out / 16 : 20000;
        assert(app_media_position_ms(2) == elapsed && !app_media_position_ms(20));
    }
    if (connected && clip_id == 109 && stage == 24) {
        unsigned pos = samples_out - baseline_samples;
        assert(app_media_position_ms(109) == (pos < 3200 ? pos / 16 : 200));
    }
    verify_spoken(samples, (size_t)length / 2);
    verify_fast(samples, (size_t)length / 2);
    verify_music(samples, (size_t)length / 2);
    if (stage==51) now_us+=25000;
    if (fail_writes) return ESP_FAIL;
    samples_out += length/2;
    if (archive_test && stage == 5 && samples_out == MAX_SAMPLES + SAMPLE_RATE/10 + 400) {
        int16_t first = ((const int16_t *)samples)[0];
        assert(reboot ? first > 2500 && first < 3500 : first > 5000);
        assert(app_media_message_export(0, exported, MAX_SAMPLES) == MAX_SAMPLES);
    }
    if (!archive_test && stage == 2 && samples_out == sizeof pcm / 2 + SAMPLE_RATE / 10)
        assert(app_media_set_volume(56)); // Pending volume must not swallow playback completion.
    if (stage == 4) app_media_stop();
    return ESP_CODEC_DEV_OK;
}

const esp_partition_t *esp_partition_find_first(int type, int subtype, const char *name)
{
    assert(type == ESP_PARTITION_TYPE_DATA && subtype == 0x43 && !strcmp(name,"messages"));
    return &partition;
}

int esp_partition_mmap(const esp_partition_t *p, size_t at, size_t size, int kind,
                       const void **base, esp_partition_mmap_handle_t *handle)
{
    assert(p == &partition && !at && size == sizeof storage && kind == ESP_PARTITION_MMAP_DATA);
    *base = storage;
    *handle = 1;
    return ESP_OK;
}

int esp_partition_read(const esp_partition_t *p, size_t at, void *out, size_t size)
{
    assert(p == &partition && at+size <= p->size);
    if (fail_storage) return ESP_FAIL;
    memcpy(out, storage+at, size);
    return ESP_OK;
}

int esp_partition_write(const esp_partition_t *p, size_t at, const void *data, size_t size)
{
    assert(p == &partition && at+size <= p->size);
    memcpy(storage+at, data, size);
    return ESP_OK;
}

int esp_partition_erase_range(const esp_partition_t *p, size_t at, size_t size)
{
    assert(p == &partition && at+size <= p->size);
    memset(storage+at, 255, size);
    return ESP_OK;
}

int jpeg_decoder_get_info(const uint8_t *in, unsigned n, jpeg_decode_picture_info_t *info)
{
    assert(*in == 255 && (n == 5 || n == MAX_JPEG));
    if (jpeg_case == 1) return ESP_FAIL;
    *info = (jpeg_decode_picture_info_t){320,240,JPEG_DOWN_SAMPLING_YUV420};
    if (jpeg_case == 2) info->width = 1024;
    if (jpeg_case == 3) info->height = 1024;
    if (jpeg_case == 4) info->sample_method = 90;
    if (jpeg_case == 5) info->sample_method = JPEG_DOWN_SAMPLING_YUV422;
    if (jpeg_case == 6) info->sample_method = JPEG_DOWN_SAMPLING_YUV444;
    if (jpeg_case >= 9) info->width = info->height = 480;
    if (jpeg_case == 10) info->height = 240;
    return ESP_OK;
}

int jpeg_decoder_process(void *engine, const jpeg_decode_cfg_t *cfg, const uint8_t *bytes,
                         unsigned size, uint8_t *out, unsigned capacity, uint32_t *written)
{
    assert(engine && cfg->output_format == JPEG_DECODE_OUT_FORMAT_RGB565);
    if (stage==51) now_us+=3000;
    assert(bytes[0] == 255 && (size == 5 || size == MAX_JPEG) && capacity >= 480 * 480 * 2);
    if (nested) {
        nested=false;
        uint8_t packet[4+FRAME_AUDIO_20+5]={5,0,0,128};
        static uint16_t thumb[224*224];
        memcpy(packet+4+FRAME_AUDIO_20, (uint8_t[]){255,216,12,255,217}, 5);
        assert(!app_media_thumbnail(packet,sizeof packet,thumb));
        static uint16_t full[480*480];
        assert(!app_media_photo(packet,sizeof packet,full));
    }
    if (jpeg_case == 7) return ESP_FAIL;
    const unsigned w = jpeg_case >= 9 ? 480 : 320;
    const unsigned h = jpeg_case >= 9 ? 480 : 240;
    for (unsigned y = 0; y < h; y++) {
        for (unsigned x = 0; x < w; x++) {
            uint16_t pixel = jpeg_case == 12 ? 0 : color(x, y);
            out[2 * (w * y + x)] = (uint8_t)(pixel >> 8);
            out[2 * (w * y + x) + 1] = (uint8_t)pixel;
        }
    }
    *written = jpeg_case == 8 ? 456 : jpeg_case == 11 ? 320 * 240 * 2 : w * h * 2;
    return ESP_OK;
}

void *bsp_audio_codec_speaker_init(void)
{
    return init_failure == 1 ? NULL : (void *)2;
}

int esp_codec_dev_open(void *s, const esp_codec_dev_sample_info_t *fmt)
{
    assert(s && fmt->sample_rate == 16000 && fmt->channel == 1 && fmt->bits_per_sample == 16);
    return init_failure == 2 ? ESP_FAIL : ESP_OK;
}

int esp_codec_dev_set_out_vol(void *s, int volume)
{
    assert(s && volume >= 1 && volume <= 85 && !in_client);
    ++volume_writes;
    if (init_failure == 3 || volume == 42) return ESP_FAIL;
    hardware_volume = (unsigned)volume;
    return ESP_OK;
}

int jpeg_new_decoder_engine(const jpeg_decode_engine_cfg_t *cfg, jpeg_decoder_handle_t *engine)
{
    assert(cfg->timeout_ms > 0);
    if (refuse_frame) return ESP_ERR_NO_MEM;
    *engine = (void *)3;
    return ESP_OK;
}

int jpeg_del_decoder_engine(jpeg_decoder_handle_t engine)
{
    assert(engine==(void*)3);
    return ESP_OK;
}

static void check_thumbnails(void)
{
    static uint16_t thumb[224*224], full[480*480];
    uint8_t packet[4+FRAME_AUDIO_20+5]={5,0,0,128};
    memcpy(packet+4+FRAME_AUDIO_20, (uint8_t[]){255,216,12,255,217}, 5);
    assert(!app_media_photo(NULL,sizeof packet,full));
    assert(!app_media_photo(packet,sizeof packet-1,full));
    assert(!app_media_photo(packet,sizeof packet,NULL));
    assert(!app_media_thumbnail(NULL,sizeof packet,thumb));
    assert(!app_media_thumbnail(packet,sizeof packet-1,thumb));
    assert(!app_media_thumbnail(packet,sizeof packet,NULL));
    jpeg_case=7;
    assert(!app_media_thumbnail(packet,sizeof packet,thumb));
    full[0]=0x55;
    assert(!app_media_photo(packet,sizeof packet,full) && full[0]==0x55);
    jpeg_case=0;
    assert(app_media_photo(packet,sizeof packet,full));
    check_pixels(full,false,false);
    jpeg_case=9;
    assert(app_media_photo(packet,sizeof packet,full));
    check_pixels(full,true,false);
    assert(app_media_thumbnail(packet,sizeof packet,thumb));
    assert(APP_THUMB_WIDTH==224 && APP_THUMB_HEIGHT==224);
    for (int y=0; y<224; ++y)
        for (int x=0; x<224; ++x)
            assert(thumb[y*224+x]==color((2*x+1)*480/448,(2*y+1)*480/448));
    jpeg_case=0;
}
static void check_jpeg(void)
{
    const uint8_t jpg[] = {255, 216, 12, 255, 217};
    const media_frame_t frame = {.jpeg = jpg, .size = 5};
    media_video_t video = {0};
    refuse_frame = true;
    assert(media_video_decode(&video, &frame) == ESP_ERR_NO_MEM && !video.engine);
    refuse_frame = false;
    nested=true;
    for (jpeg_case = 1; jpeg_case <= 12; jpeg_case++) {
        const bool success = media_video_decode(&video, &frame) == ESP_OK;
        assert(success == (jpeg_case == 5 || jpeg_case == 6 || jpeg_case == 9 || jpeg_case == 12));
        if (success) check_pixels(video.pixels, jpeg_case == 9, jpeg_case == 12);
    }
    assert(!nested);
    const media_frame_t bad = {.jpeg = jpg, .size = 196609};
    assert(media_video_decode(&video, &bad) == ESP_ERR_INVALID_SIZE);
    jpeg_case = 0;
    free(video.pixels);
    free(video.input);
}

int main(int argc, char **argv)
{
    archive_test = argc == 3;
    damaged = archive_test && !strcmp(argv[2],"damaged");
    early_mount = archive_test && !strcmp(argv[2],"early");
    reboot = archive_test && !strcmp(argv[2],"reboot");
    assert(app_media_volume() == 80 && !app_media_set_volume(35));
    assert(!app_media_message_identity(0));
    assert(!app_media_messages_ready() && !app_media_message_export(0, exported, MAX_SAMPLES));
    if (archive_test) prepare_flash();
    observer_enabled = argc == 1;
    check_frame_slots();
    check_jpeg();
    check_thumbnails();
    for (init_failure = 1; init_failure <= 4; init_failure++) {
        assert(app_media_start(event, frame) != ESP_OK);
    }
    init_failure = 0;
    assert(!app_media_play(pcm, sizeof pcm, false, 0));
    assert(app_media_start(NULL, frame) == ESP_ERR_INVALID_ARG);
    if (observer_enabled) {
        app_media_set_reference(reference);
        app_media_set_stream_pause(observe_pause);
    }
    if (observer_enabled) {
        assert(app_media_start(event, frame) == ESP_OK);
    } else {
        held = app_media_alloc_frame();
        assert(held && !((uintptr_t)held % sizeof(uint32_t)));
        assert(app_media_start_exchange(event, NULL) == ESP_ERR_INVALID_ARG);
        assert(app_media_start_exchange(event, exchange_frame) == ESP_OK);
    }
    app_media_set_reference(NULL); // registration closes when startup succeeds
    app_media_set_stream_pause(NULL);
    assert(app_media_start(event, frame) == ESP_ERR_INVALID_STATE);
    assert(!app_media_play(pcm, 1, false, 0));
    assert(!app_media_play(pcm, 2, true, 0));
    video[0] = 5;
    video[FRAME_PREFIX] = video[FRAME_PREFIX+3] = 255;
    video[FRAME_PREFIX+1] = 216;
    video[FRAME_PREFIX+4] = 217;
    if (early_mount) app_media_message_mount();
    if (setjmp(exit_test) == 0) worker_fn(worker_arg);
    if (archive_test) {
        assert(stage == (early_mount || damaged ? 1u : 7u));
        free(held);
        puts("recording export, append, delayed mount and replay PASS");
        return 0;
    }
    assert(stage == 58 + sizeof songs/sizeof songs[0] && !reference_count);
    assert(pause_events == (observer_enabled ? 7u : 0u));
    if (!observer_enabled) { assert(decoder && decoder != held); free(held); }
    puts("media worker commands, microphone handoff, pause, cancellation, replay and streaming PASS");
}
