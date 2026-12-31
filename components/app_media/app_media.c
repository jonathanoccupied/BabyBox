#include "app_media.h"

#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include "bsp/esp_mosaico.h"
#include "esp_codec_dev.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "media_core.h"
#include "media_video.h"
#include "message_store.h"
#include "message_archive.h"
#include "message_cards.h"
#include "media_stream.h"

static const char *TAG = "babybox_media";

enum {
    MESSAGES_SUBTYPE = 0x43,
    OUTPUT_VOLUME = 80,
    QUANTUM = SAMPLE_RATE / 1000 * QUANTUM_MS,  // 25 ms between command checks
    DRAIN_SAMPLES = SAMPLE_RATE / 10,
    WORKER_STACK = 16 * 1024,  // HTTPS client callbacks, internal RAM for flash I/O
    READ_BLOCK = 4096,
    WORKER_PRIORITY = 5,
};

_Static_assert(FRAME_AUDIO % (QUANTUM * sizeof(int16_t)) == 0, "whole video audio quanta");
_Static_assert(FRAME_AUDIO_20 % (QUANTUM * sizeof(int16_t)) == 0, "whole 20 fps audio quanta");
_Static_assert(DRAIN_SAMPLES % QUANTUM == 0, "whole silence quanta");

typedef struct {
    QueueHandle_t commands;
    SemaphoreHandle_t lock;
    void (*event)(int kind, unsigned token);
    void (*frame)(const uint16_t *rgb565, unsigned token);
    app_media_exchange_t exchange;
    esp_codec_dev_handle_t speaker;
    const esp_partition_t *partition;
    SemaphoreHandle_t storage_lock;
    message_log_t log;
    message_archive_t *archive;
    const void *mapping;
    esp_partition_mmap_handle_t mapping_handle;
    bool storage_open; // under storage_lock, independent of the live capture buffer
    atomic_bool indexed;
    media_video_t jpeg;
    stream_t stream;
    uint8_t *packet;
    int16_t sound[QUANTUM];
    capture_t capture;
    unsigned record_token;
    bool recording;
    atomic_int messages;
    atomic_uint requested_record;
    atomic_uint playback;
    atomic_uint position_selection, position_token, position_ms;
    atomic_uint volume;
    atomic_uint requested_volume;
} service_t;

// One board, one I2S transmitter, one application-lifetime service.
static service_t *service;
static void (*speaker_reference)(const int16_t *, size_t);
static void (*stream_pause)(bool);

void app_media_set_stream_pause(void (*notify)(bool))
{
    if (!service) stream_pause = notify;
}

void app_media_set_reference(void (*reference)(const int16_t *, size_t))
{
    if (!service) speaker_reference = reference;
}

static bool io_read(size_t offset, void *out, size_t size)
{
    return esp_partition_read(service->partition, offset, out, size) == ESP_OK;
}

static bool io_write(size_t offset, const void *bytes, size_t size)
{
    return esp_partition_write(service->partition, offset, bytes, size) == ESP_OK;
}

static bool io_erase(size_t offset, size_t size)
{
    return esp_partition_erase_range(service->partition, offset, size) == ESP_OK;
}

static void wake_worker(void)
{
    // A full queue already wakes the worker. Never replace a player command.
    const command_t wake = {.op = CONTROL};
    (void)xQueueSend(service->commands, &wake, 0);
}

static void publish_count(service_t *s)
{
    unsigned nand = s->archive ? s->archive->count : 0;
    atomic_store(&s->messages, s->log.count + nand);
}

static void open_messages(service_t *s)
{
    s->partition = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, MESSAGES_SUBTYPE, "messages");
    if (!s->partition || s->partition->size != LOG_BYTES || s->partition->encrypted) {
        ESP_LOGE(TAG, "Message partition unavailable or incompatible");
        return;
    }
    bool indexed = message_scan(&s->log, (message_io_t){io_read, io_erase, io_write});
    if (!indexed) {
        ESP_LOGE(TAG, "Read error while indexing messages, disabling writes");
        if (!s->log.count) return;
    }
    s->capture.bytes = heap_caps_malloc(MAX_SAMPLES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s->capture.bytes) {
        ESP_LOGE(TAG, "No PSRAM for message buffer");
        return;
    }
    // The export caller may have a PSRAM stack. Establish a read-only mapping
    // from this internal-RAM task to avoid flash driver calls on that stack.
    if (esp_partition_mmap(s->partition, 0, LOG_BYTES, ESP_PARTITION_MMAP_DATA,
                           &s->mapping, &s->mapping_handle) != ESP_OK) {
        ESP_LOGE(TAG, "Message export mapping unavailable");
        s->mapping = NULL;
    }
    message_cards_init(wake_worker);
    s->storage_open = true;
    publish_count(s);
    atomic_store(&s->indexed, indexed);
    ESP_LOGI(TAG, "Message service ready, %u saved", s->log.count);
}

static bool use_partition(const service_t *s)
{
    return message_has_room(&s->log) && (!s->archive || !s->archive->count);
}

static bool can_record(service_t *s)
{
    if (!s->capture.bytes || !atomic_load(&s->indexed)) return false;
    if (xSemaphoreTake(s->storage_lock, portMAX_DELAY) != pdTRUE) return false;
    bool available = atomic_load(&s->messages) < MESSAGE_LIMIT &&
                     (use_partition(s) || message_archive_has_room(s->archive));
    xSemaphoreGive(s->storage_lock);
    return available;
}

static bool append_message(service_t *s, size_t length)
{
    if (xSemaphoreTake(s->storage_lock, portMAX_DELAY) != pdTRUE) return false;
    bool saved = atomic_load(&s->messages) < MESSAGE_LIMIT &&
                 (use_partition(s) ? message_append(&s->log, s->capture.bytes, length)
                                   : message_archive_append(s->archive, s->capture.bytes, length));
    if (saved) {
        message_cards_publish((unsigned)atomic_load(&s->messages), s->capture.bytes, length);
        publish_count(s);
    }
    xSemaphoreGive(s->storage_lock);
    return saved;
}

static void finish_capture(service_t *s, size_t length)
{
    unsigned token = s->record_token;
    if (!length) {
        s->event(APP_MEDIA_EMPTY, token);
        return;
    }
    if (!append_message(s, length)) {
        ESP_LOGE(TAG, "Message full or commit/verification failed");
        s->event(APP_MEDIA_ERROR, token);
        return;
    }
    ESP_LOGI(TAG, "Message saved, %d total", atomic_load(&s->messages));
    s->event(APP_MEDIA_SAVED, token);
}

static void switch_capture(service_t *s, const command_t *cmd)
{
    const bool begin = cmd->op == RECORD && can_record(s);
    xSemaphoreTake(s->lock, portMAX_DELAY);
    const bool was_recording = s->recording;
    s->recording = begin;
    if (s->recording) {
        s->capture = (capture_t){.bytes = s->capture.bytes};
        s->record_token = cmd->token;
    }
    xSemaphoreGive(s->lock);
    if (cmd->op == FINISH || cmd->op == FINISH_ON_WAKE) {
        // A fast second tap can replace RECORD in the one-element mailbox.
        if (!was_recording || s->record_token != cmd->token) {
            s->event(APP_MEDIA_EMPTY, cmd->token);
            return;
        }
        finish_capture(s, cmd->op == FINISH_ON_WAKE ? capture_size_before_wake(&s->capture)
                                                     : capture_size(&s->capture));
    }
    if (cmd->op == RECORD && !s->recording) s->event(APP_MEDIA_ERROR, cmd->token);
}

static void clear_stream(service_t *s)
{
    video_report(TAG, &s->stream.timing);
    if (s->stream.item.close_clip) s->stream.item.close_clip();
    s->stream = (stream_t){0};
}

static bool open_clip(service_t *s, const command_t *cmd)
{
    if (cmd->op == PLAY) return cmd->open_clip(cmd->clip);
    if (!s->packet) {
        s->packet = heap_caps_malloc(FRAME_PREFIX + MAX_JPEG, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    if (!s->packet) return false;
    if (!cmd->open_music) return cmd->open_clip(cmd->clip);
    unsigned skipped = UINT32_MAX;
    if (!cmd->open_music(cmd->clip, cmd->start_ms, &skipped)) return false;
    if (skipped > cmd->start_ms || skipped % PACKET_UNIT_MS) {
        cmd->close_clip();
        return false;
    }
    s->stream.skip_ms = cmd->start_ms - skipped;
    return true;
}

static size_t load_message(service_t *s, unsigned ordinal, uint8_t *dst, size_t capacity, bool exporting)
{
    if (xSemaphoreTake(s->storage_lock, portMAX_DELAY) != pdTRUE) return 0;
    size_t length = 0;
    if (ordinal >= s->log.count) {
        length = message_archive_read(s->archive, ordinal - s->log.count, dst, capacity);
    } else if (!exporting || s->mapping) {
        length = message_read(&s->log, ordinal, dst, capacity, exporting ? s->mapping : NULL);
    }
    if (length) message_cards_publish(ordinal, dst, length);
    xSemaphoreGive(s->storage_lock);
    return length;
}

static bool interrupted(void)
{
    return uxQueueMessagesWaiting(service->commands) != 0;
}

// Borrow the idle capture buffer. Never wait on the export lock or start a
// second NAND block once a player command is queued.
static void load_card(service_t *s, unsigned ordinal)
{
    if (xSemaphoreTake(s->storage_lock, 0) != pdTRUE) {
        message_cards_retry(ordinal);
        return;
    }
    uint8_t *raw = s->capture.bytes;
    size_t n = ordinal < s->log.count
        ? message_read(&s->log, ordinal, raw, MAX_SAMPLES, s->mapping)
        : message_archive_read_idle(s->archive, ordinal - s->log.count,
                                    raw, MAX_SAMPLES, interrupted);
    if (interrupted()) message_cards_retry(ordinal);
    else message_cards_publish(ordinal, raw, n);
    xSemaphoreGive(s->storage_lock);
}

static void select_stream(service_t *s, command_t cmd)
{
    clear_stream(s);
    switch_capture(s, &cmd);
    if (cmd.op == MESSAGE) {
        cmd.length = load_message(s, (unsigned)cmd.index, s->capture.bytes, MAX_SAMPLES, false);
        if (!cmd.length) {
            ESP_LOGE(TAG, "Message inaccessible or damaged");
            s->event(APP_MEDIA_ERROR, cmd.token);
            return;
        }
        cmd.data = s->capture.bytes;
    } else if (cmd.op != PLAY && cmd.op != MOVIE) {
        return;
    }
    video_timing_t *timing = &s->stream.timing;
    timing->request_us = cmd.requested_us;
    int64_t open_start = video_start(timing);
    s->stream.samples = (uint64_t)cmd.start_ms * (SAMPLE_RATE / 1000);
    atomic_store(&s->position_ms, cmd.start_ms);
    atomic_store(&s->position_token, cmd.token);
    atomic_store(&s->position_selection, cmd.selection);
    if (cmd.read_clip && !open_clip(s, &cmd)) {
        timing->request_us = 0;
        ESP_LOGE(TAG, "Stream open failed");
        if ((atomic_load(&s->playback) & ~PAUSE_BIT) == cmd.selection) {
            s->event(APP_MEDIA_ERROR, cmd.token);
        }
        return;
    }
    timing->queued_ms = (unsigned)((open_start - cmd.requested_us) / 1000);
    timing->open_us = video_start(timing) - open_start;
    s->stream.item = cmd;
    s->stream.drain = DRAIN_SAMPLES;
    s->stream.target = sizeof(uint32_t);
}

// Consume at most one transport callback per worker cycle so the mailbox
// stays responsive even when a read yields only a few bytes.
static esp_err_t read_packet(service_t *s)
{
    stream_t *stream = &s->stream;
    size_t need = stream->target - stream->received;
    if (need > READ_BLOCK) need = READ_BLOCK;
    int64_t start = video_start(&stream->timing);
    int got = stream->item.read_clip(s->packet + stream->received, need);
    stream->timing.read_us += video_interval(start, &stream->timing.max_read_ms);
    if (got < 0 || (size_t)got > need) return ESP_FAIL;
    if (!got) {
        if (stream->received || !stream->seen_frame) return ESP_ERR_INVALID_SIZE;
        stream->item.read_clip = NULL;
        return ESP_OK;
    }
    stream->received += (size_t)got;
    if (stream->received < stream->target) return ESP_OK;
    if (stream->target == sizeof(uint32_t)) {
        const uint32_t jpeg = media_jpeg_size(s->packet);
        if (!jpeg) return ESP_ERR_INVALID_SIZE;
        stream->target = sizeof(uint32_t) + media_audio_size(s->packet) + jpeg;
        return ESP_OK;
    }
    stream->item.data = s->packet;
    stream->item.length = stream->target;
    stream->received = 0;
    stream->target = sizeof(uint32_t);
    return ESP_OK;
}

static esp_err_t read_speech(service_t *s)
{
    stream_t *stream = &s->stream;
    int got = stream->item.read_clip(s->sound, sizeof s->sound);
    if (got < 0 || (got & 1) || (size_t)got > sizeof s->sound) return ESP_FAIL;
    if (!got) {
        if (!stream->seen_frame) return ESP_ERR_INVALID_SIZE;
        stream->item.read_clip = NULL;
        return ESP_OK;
    }
    // Keep these samples until the next mailbox check, including across pause.
    stream->seen_frame = true;
    stream->received = (size_t)got;
    return ESP_OK;
}

static esp_err_t load_frame(service_t *s)
{
    command_t *item = &s->stream.item;
    media_frame_t frame;
    if (!split_frame(item->data, item->length, &frame)) return ESP_ERR_INVALID_SIZE;
    if (!item->audio_only) {
        video_timing_t *timing = &s->stream.timing;
        int64_t start = video_start(timing);
        const esp_err_t err = media_video_decode(&s->jpeg, &frame);
        video_interval(start, &timing->max_decode_ms);
        if (err != ESP_OK) return err;
        start = video_start(timing);
        if (s->exchange) s->exchange(&s->jpeg.pixels, item->token);
        else s->frame(s->jpeg.pixels, item->token);
        video_interval(start, &timing->max_publish_ms);
        if (!timing->frames) {
            timing->first_ms = (unsigned)((video_start(timing) - timing->request_us) / 1000);
        }
        ++timing->frames;
    }
    queue_frame_pcm(&s->stream, &frame);
    const size_t consumed = sizeof(uint32_t) + frame.pcm_size + frame.size;
    item->data += consumed;
    item->length -= consumed;
    return ESP_OK;
}

static size_t copy_audio(service_t *s)
{
    stream_t *stream = &s->stream;
    command_t *item = &stream->item;
    if (stream->pending) {
        memcpy(s->sound, stream->frame_pcm, sizeof s->sound);
        stream->frame_pcm += sizeof s->sound;
        stream->pending -= sizeof s->sound;
        return sizeof s->sound;
    }
    if (!item->length) {
        memset(s->sound, 0, sizeof s->sound);
        stream->drain -= QUANTUM;
        return sizeof s->sound;
    }
    if (item->op == MESSAGE) {
        size_t count = item->length > QUANTUM ? QUANTUM : item->length;
        for (size_t i = 0; i < count; i++) s->sound[i] = decode_voice(item->data[i]);
        item->length -= count;
        item->data += count;
        return count * sizeof(int16_t);
    }
    size_t size = item->length > sizeof s->sound ? sizeof s->sound : item->length;
    memcpy(s->sound, item->data, size);
    item->length -= size;
    item->data += size;
    return size;
}

static esp_err_t pump(service_t *s)
{
    stream_t *stream = &s->stream;
    if (stream->item.read_clip && !stream->item.length && !stream->pending) {
        if (stream->item.op == MOVIE) return read_packet(s);
        if (!stream->received) return read_speech(s);
    }
    if (stream->item.op == MOVIE && stream->item.length && !stream->pending) {
        const esp_err_t err = load_frame(s);
        if (err != ESP_OK || !stream->pending) return err;
    }
    size_t size;
    if (stream->item.op == PLAY && stream->received) {
        size = stream->received;
        stream->received = 0;
    } else {
        size = copy_audio(s);
    }
    if (speaker_reference) speaker_reference(s->sound, size / sizeof(s->sound[0]));
    int64_t start = video_start(&stream->timing);
    int status = esp_codec_dev_write(s->speaker, s->sound, (int)size);
    video_interval(start, &stream->timing.max_write_ms);
    if (status != ESP_CODEC_DEV_OK) return ESP_FAIL;
    if (stream->drain == DRAIN_SAMPLES) {
        stream->samples += size / sizeof(int16_t);
        atomic_store(&s->position_ms, (unsigned)(stream->samples / (SAMPLE_RATE / 1000)));
    }
    return ESP_OK;
}

static void apply_volume(service_t *s)
{
    const unsigned level = atomic_exchange(&s->requested_volume, 0);
    if (!level || level == atomic_load(&s->volume)) return;
    if (esp_codec_dev_set_out_vol(s->speaker, (int)level) == ESP_CODEC_DEV_OK) {
        atomic_store(&s->volume, level);
    } else {
        ESP_LOGE(TAG, "Speaker volume update failed");
    }
}

static void worker(void *context)
{
    service_t *s = context;
    if (xSemaphoreTake(s->storage_lock, portMAX_DELAY) == pdTRUE) {
        open_messages(s);
        xSemaphoreGive(s->storage_lock);
    }
    bool awaiting_command = false;
    for (;;) {
        command_t cmd;
        unsigned ordinal = 0;
        bool load = s->stream.item.op == STOP && !s->recording && message_cards_next(&ordinal);
        const TickType_t timeout = load ? 0 : s->stream.item.op == STOP ? portMAX_DELAY :
                                   (s->stream.paused || awaiting_command) ? pdMS_TO_TICKS(20) : 0;
        awaiting_command = false;
        const bool received = xQueueReceive(s->commands, &cmd, timeout) == pdTRUE;
        apply_volume(s);
        if (received && cmd.op != CONTROL) {
            select_stream(s, cmd);
            continue;
        }
        if (s->stream.item.op == STOP) {
            if (load && !received) load_card(s, ordinal);
            continue;
        }
        // A replacement may have arrived just after the queue wait timed out.
        // Its default playing state must never wake the previous paused stream.
        const unsigned playback = atomic_load(&s->playback);
        if ((playback & ~PAUSE_BIT) != s->stream.item.selection) {
            // Let a preempted producer finish its queue write without spinning.
            awaiting_command = true;
            continue;
        }
        const bool paused = (playback & PAUSE_BIT) != 0;
        if (paused != s->stream.paused) {
            s->stream.paused = paused;
            if (stream_pause && s->stream.item.read_clip) stream_pause(paused);
        }
        if (paused) continue;
        const esp_err_t err = pump(s);
        if (err != ESP_OK || !s->stream.drain) {
            if (err != ESP_OK) {
                if (!s->stream.item.music) atomic_store(&s->position_selection, 0);
                ESP_LOGE(TAG, "Playback failed: %s", esp_err_to_name(err));
            }
            const unsigned token = s->stream.item.token;
            clear_stream(s);
            if ((atomic_load(&s->playback) & ~PAUSE_BIT) == (playback & ~PAUSE_BIT)) {
                s->event(err == ESP_OK ? APP_MEDIA_DONE : APP_MEDIA_ERROR, token);
            }
        }
    }
}

static esp_err_t open_speaker(service_t *s)
{
    s->speaker = bsp_audio_codec_speaker_init();
    if (!s->speaker) return ESP_ERR_NOT_FOUND;
    esp_codec_dev_sample_info_t format = {
        .sample_rate = SAMPLE_RATE, .bits_per_sample = 16, .channel = 1,
    };
    if (esp_codec_dev_open(s->speaker, &format) != ESP_CODEC_DEV_OK) return ESP_FAIL;
    if (esp_codec_dev_set_out_vol(s->speaker, OUTPUT_VOLUME) != ESP_CODEC_DEV_OK) {
        if (esp_codec_dev_close(s->speaker) != ESP_CODEC_DEV_OK) {
            ESP_LOGE(TAG, "Speaker close failed during rollback");
        }
        return ESP_FAIL;
    }
    return ESP_OK;
}

static esp_err_t start(void (*event)(int, unsigned), void (*frame)(const uint16_t *, unsigned),
                       app_media_exchange_t exchange)
{
    if (service) return ESP_ERR_INVALID_STATE;
    if (!event || (!frame && !exchange)) return ESP_ERR_INVALID_ARG;
    service_t *s = calloc(1, sizeof *s);
    if (!s) return ESP_ERR_NO_MEM;
    s->event = event;
    s->frame = frame;
    s->exchange = exchange;
    atomic_init(&s->messages, 0);
    atomic_init(&s->indexed, false);
    atomic_init(&s->requested_record, 0);
    atomic_init(&s->playback, 0);
    atomic_init(&s->position_ms, 0);
    atomic_init(&s->position_token, 0);
    atomic_init(&s->position_selection, 0);
    atomic_init(&s->volume, OUTPUT_VOLUME);
    atomic_init(&s->requested_volume, 0);
    s->commands = xQueueCreate(1, sizeof(command_t));
    s->lock = xSemaphoreCreateMutex();
    s->storage_lock = xSemaphoreCreateMutex();
    esp_err_t err = s->commands && s->lock && s->storage_lock ? open_speaker(s) : ESP_ERR_NO_MEM;
    if (err == ESP_OK) {
        service = s;
        if (xTaskCreate(worker, "media", WORKER_STACK, s, WORKER_PRIORITY, NULL) == pdPASS) {
            ESP_LOGI(TAG, "Speaker ready at %d Hz, volume=%d", SAMPLE_RATE, OUTPUT_VOLUME);
            return ESP_OK;
        }
        service = NULL;
        if (esp_codec_dev_close(s->speaker) != ESP_CODEC_DEV_OK) {
            ESP_LOGE(TAG, "Speaker close failed during rollback");
        }
        err = ESP_ERR_NO_MEM;
    }
    if (s->commands) vQueueDelete(s->commands);
    if (s->lock) vSemaphoreDelete(s->lock);
    if (s->storage_lock) vSemaphoreDelete(s->storage_lock);
    free(s);
    ESP_LOGE(TAG, "Media unavailable: %s", esp_err_to_name(err));
    return err;
}

esp_err_t app_media_start(void (*event)(int, unsigned), void (*frame)(const uint16_t *, unsigned))
{
    return start(event, frame, NULL);
}

esp_err_t app_media_start_exchange(void (*event)(int, unsigned), app_media_exchange_t exchange)
{
    return start(event, NULL, exchange);
}

unsigned app_media_volume(void)
{
    return service ? atomic_load(&service->volume) : OUTPUT_VOLUME;
}

bool app_media_set_volume(unsigned level)
{
    if (!service || level < 1 || level > 85) return false;
    atomic_store(&service->requested_volume, level);
    wake_worker();
    return true;
}

static bool post(command_t cmd)
{
    if (!service) return false;
    if (cmd.op == MOVIE && !cmd.audio_only) cmd.requested_us = esp_timer_get_time();
    const unsigned previous = atomic_load(&service->playback);
    cmd.selection = (previous & ~PAUSE_BIT) + 2u;
    atomic_store(&service->playback, cmd.selection);
    if (xQueueOverwrite(service->commands, &cmd) == pdPASS) return true;
    atomic_store(&service->playback, previous);
    return false;
}

bool app_media_play(const uint8_t *data, size_t length, bool video, unsigned token)
{
    if (!data || !length || (!video && (length & 1))) return false;
    if (video && (length < sizeof(uint32_t) ||
                  length < sizeof(uint32_t) + media_audio_size(data) + 4)) return false;
    return post((command_t){.op = video ? MOVIE : PLAY, .token = token, .data = data, .length = length});
}

static bool stream_packets(unsigned clip, unsigned token, bool (*open)(unsigned),
                           int (*read)(void *, size_t), void (*close)(void), bool audio_only)
{
    if (!open || !read || !close) return false;
    return post((command_t){.op = MOVIE, .token = token, .clip = clip, .audio_only = audio_only,
                            .open_clip = open, .read_clip = read, .close_clip = close});
}

bool app_media_stream(unsigned clip, unsigned token, bool (*open)(unsigned),
                      int (*read)(void *, size_t), void (*close)(void))
{
    return stream_packets(clip, token, open, read, close, false);
}

bool app_media_stream_audio(unsigned clip, unsigned token, bool (*open)(unsigned),
                            int (*read)(void *, size_t), void (*close)(void))
{
    return stream_packets(clip, token, open, read, close, true);
}

unsigned app_media_pcm_ms(size_t length)
{
    return (unsigned)(length / PCM_BYTES_PER_MS);
}

bool app_media_play_music(const uint8_t *data, size_t length, unsigned token, unsigned start_ms)
{
    start_ms -= start_ms % QUANTUM_MS;
    const uint64_t offset = (uint64_t)start_ms * PCM_BYTES_PER_MS;
    if (!data || (length & 1) || offset >= length) return false;
    return post((command_t){.op = PLAY, .token = token, .music = true, .start_ms = start_ms,
                            .data = data + (size_t)offset, .length = length - (size_t)offset});
}

bool app_media_stream_music(unsigned clip, unsigned token, unsigned start_ms,
                            bool (*open)(unsigned, unsigned, unsigned *),
                            int (*read)(void *, size_t), void (*close)(void))
{
    if (!open || !read || !close) return false;
    return post((command_t){.op = MOVIE, .token = token, .clip = clip, .audio_only = true, .music = true,
                            .start_ms = start_ms - start_ms % QUANTUM_MS,
                            .open_music = open, .read_clip = read, .close_clip = close});
}

bool app_media_speak(unsigned clip, unsigned token, bool (*open)(unsigned),
                     int (*read)(void *, size_t), void (*close)(void))
{
    if (!open || !read || !close) return false;
    return post((command_t){.op = PLAY, .token = token, .clip = clip,
                            .open_clip = open, .read_clip = read, .close_clip = close});
}

uint32_t app_media_position_ms(unsigned token)
{
    service_t *s = service;
    if (!s) return 0;
    const unsigned selection = atomic_load(&s->playback) & ~PAUSE_BIT;
    if (!selection || atomic_load(&s->position_selection) != selection ||
        atomic_load(&s->position_token) != token) return 0;
    unsigned value = atomic_load(&s->position_ms);
    return (atomic_load(&s->playback) & ~PAUSE_BIT) == selection ? value : 0;
}

void app_media_pause(bool paused)
{
    if (!service) return;
    if (paused) atomic_fetch_or(&service->playback, PAUSE_BIT);
    else atomic_fetch_and(&service->playback, ~PAUSE_BIT);
}

void app_media_stop(void)
{
    post((command_t){.op = STOP});
}

void app_media_record(unsigned token)
{
    if (!service) return;
    atomic_store(&service->requested_record, token);
    post((command_t){.op = RECORD, .token = token});
}

void app_media_finish(void)
{
    if (service) post((command_t){.op = FINISH, .token = atomic_load(&service->requested_record)});
}

void app_media_finish_on_wake(void)
{
    if (service) post((command_t){.op = FINISH_ON_WAKE, .token = atomic_load(&service->requested_record)});
}

void app_media_pcm(const int16_t *samples, size_t count)
{
    service_t *s = service;
    if (!s || !samples || !count || xSemaphoreTake(s->lock, 0) != pdTRUE) return;
    const bool done = s->recording && capture_feed(&s->capture, samples, count);
    const unsigned token = s->record_token;
    xSemaphoreGive(s->lock);
    if (done) s->event(APP_MEDIA_FINISH_REQUEST, token);
}

void app_media_message_mount(void)
{
    service_t *s = service;
    if (!s || xSemaphoreTake(s->storage_lock, portMAX_DELAY) != pdTRUE) return;
    bool mounted = s->archive != NULL;
    xSemaphoreGive(s->storage_lock);
    if (mounted) return;
    message_archive_t *archive = heap_caps_malloc(sizeof *archive, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!archive || !message_archive_scan(archive)) {
        ESP_LOGE(TAG, "Recording archive unavailable");
        heap_caps_free(archive);
        return;
    }
    if (xSemaphoreTake(s->storage_lock, portMAX_DELAY) == pdTRUE) {
        if (!s->archive) {
            s->archive = archive;
            if (s->storage_open) publish_count(s);
            archive = NULL;
        }
        xSemaphoreGive(s->storage_lock);
    }
    heap_caps_free(archive);
}

bool app_media_messages_ready(void)
{
    return service && atomic_load(&service->indexed);
}

uint32_t app_media_message_identity(unsigned ordinal)
{
    service_t *s = service;
    if (!app_media_messages_ready() || xSemaphoreTake(s->storage_lock, portMAX_DELAY) != pdTRUE)
        return 0;
    uint32_t id = 0;
    if (ordinal < s->log.count) {
        id = (uint32_t)s->log.pages[ordinal] + 1;
    } else if (s->archive && ordinal - s->log.count < s->archive->count) {
        id = UINT32_C(0x80000000) | s->archive->ids[ordinal - s->log.count];
    }
    xSemaphoreGive(s->storage_lock);
    return id;
}

size_t app_media_message_export(unsigned ordinal, int16_t *dst, size_t capacity)
{
    if (!dst || !capacity || !app_media_messages_ready() ||
        ordinal >= (unsigned)app_media_message_count()) return 0;
    // Use the caller's output as the encoded scratch. Expand backwards to
    // avoid overlapping unread bytes and never borrow the live capture.
    uint8_t *raw = (uint8_t *)dst;
    size_t n = load_message(service, ordinal, raw, capacity, true);
    for (size_t i = n; i > 0; --i) dst[i - 1] = decode_voice(raw[i - 1]);
    return n;
}

int app_media_message_count(void)
{
    return service ? atomic_load(&service->messages) : 0;
}

bool app_media_message_play_ordinal(unsigned ordinal, unsigned token)
{
    if (ordinal >= (unsigned)app_media_message_count()) return false;
    return post((command_t){.op = MESSAGE, .token = token, .index = (int)ordinal});
}

bool app_media_message(int index, unsigned token)
{
    int count = app_media_message_count();
    if (index < 0 || index >= count) return false;
    return app_media_message_play_ordinal((unsigned)(count - 1 - index), token);
}
