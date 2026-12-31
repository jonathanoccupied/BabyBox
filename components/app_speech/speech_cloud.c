// SPDX-License-Identifier: Apache-2.0
#include "speech_cloud.h"

#include <stdlib.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "speech_models.h"
#include "speech_echo.h"

#define CLOUD_TAG "toy_voice"

enum {
    ASR_STACK_BYTES = 16 * 1024,
    ASR_PRIORITY = 3,
    SAMPLE_LIMIT = 5 * SPEECH_RATE,
    // A wake can interrupt playback of a private voice message. Drain both
    // TX and RX queues (six 240-sample I2S DMA buffers per direction).
    FLUSH_SAMPLES = SPEECH_RATE / 5,
    // The callback runs before the codec write. Credit only the first
    // three of four 25 ms zero blocks and retain a 125 ms guard.
    DRAINED_FLUSH = SPEECH_RATE / 8,
    MIN_SPEECH = SPEECH_RATE / 10,
    // Short fragments are often followed by another word from the child.
    PHRASE_SAMPLES = SPEECH_RATE / 3,
    FRAGMENT_SILENCE = SPEECH_RATE * 16 / 25,
    PHRASE_SILENCE = SPEECH_RATE / 2,
    PADDING = SPEECH_RATE / 5,
    MIN_LEVEL = 135, QUIET_LEVEL = 55, SOFT_LEVEL = 90,
    QUIET_LEAD = SPEECH_RATE / 12, SOFT_SPEECH = SPEECH_RATE / 5,
    BURST_GAP = SPEECH_RATE / 5,
    PARTIAL_MIN = SPEECH_RATE * 650 / 1000,
    PARTIAL_INTERVAL = SPEECH_RATE * 750 / 1000,
    // A blocked predecessor must not keep a stale question queued longer.
    QUEUE_LIMIT = SPEECH_RATE * 138 / 10,
    WAIT_LIMIT = SPEECH_RATE * 303 / 10,  // 30 s turn + delivery margin
};

enum turn_phase { TURN_IDLE, TURN_COLLECTING, TURN_SILENT, TURN_LOST, TURN_QUEUED, TURN_SENT };

typedef struct {
    int16_t *samples;
    size_t count, start, end;
    unsigned route, clip;
    int answer;
} recognition_job_t;

struct speech_cloud {
    speech_connected_t connected;
    speech_recognize_t recognize;
    speech_partial_t partial;
    const atomic_uint *requested;
    TaskHandle_t worker;

    // Only the microphone task touches this turn. A new route immediately
    // discards the previous unsent utterance, even if HTTP is still busy.
    bool online_turn;
    enum turn_phase phase;
    int16_t *samples;
    size_t count;
    unsigned route;
    size_t skip, flush, quiet;
    unsigned peak;
    size_t waited;
    size_t next_partial; // Zero means disabled or already finalized.
    size_t voiced;
    size_t first;
    size_t last;

    // One writer in each direction: mic sets busy, worker clears it.
    // The worker exclusively owns the job and its PCM while busy is true.
    atomic_bool busy;
    atomic_uint ready_clip; // reset only when dispatching the next job
    recognition_job_t job;
};

// The render task may consume the result well after the worker finishes.
// Keep this generation until the UI advances to a different route.
static atomic_uint pending_route;
static atomic_uint recognition_route;
// Private to the sole recognition worker, valid only inside recognize().
static speech_cloud_t *recognizing;

bool app_speech_reply_ready(unsigned clip)
{
    if (!recognizing || clip < 0x60000000 || clip > 0x7ffffffe ||
        atomic_load(recognizing->requested) != recognizing->job.route) return false;
    unsigned none = 0;
    return atomic_compare_exchange_strong(&recognizing->ready_clip, &none, clip);
}

bool app_speech_turn_active(void)
{
    if (!recognizing) return false;
    unsigned requested = atomic_load(recognizing->requested);
    // On early delivery the mic switches back to passive, followed by the
    // UI assigning its own passive route. A new command supersedes both.
    return requested == recognizing->job.route ||
           (atomic_load(&recognizing->ready_clip) && (requested & 3) == APP_SPEECH_PASSIVE);
}

unsigned app_speech_recognition_route(void)
{
    return atomic_load(&recognition_route);
}

bool speech_cloud_pending(unsigned route)
{
    return route != 0 && atomic_load(&pending_route) == route;
}

static bool valid_answer(int answer, unsigned clip)
{
    switch (answer) {
    case APP_SPEECH_VIDEO:
    case APP_SPEECH_MUSIC:
        return clip < 0x60000000u;
    case APP_SPEECH_LISTEN:
        // Library, synthesized reply, or a one-based local recording.
        return clip <= 0x7ffffffeu || (clip > 0x80000000u && clip <= 0x80000400u);
    case APP_SPEECH_PHOTO:
        return clip && clip < 0x60000000u;
    case APP_SPEECH_RECORD:
    case APP_SPEECH_BROWSE:
    case APP_SPEECH_BROWSE_MUSIC:
    case APP_SPEECH_BROWSE_MESSAGES:
    case APP_SPEECH_BROWSE_PHOTOS:
        return !clip;
    case APP_SPEECH_VOLUME:
        return clip >= 1 && clip <= 85;
    default:
        return (answer >= APP_SPEECH_PAUSE && answer <= APP_SPEECH_TIMEOUT) ||
               answer == APP_SPEECH_MISSING || answer == APP_SPEECH_CLARIFY ||
               answer == APP_SPEECH_UNHEARD || answer == APP_SPEECH_SERVICE_ERROR;
    }
}

static void run_recognition(speech_cloud_t *cloud)
{
    if (!atomic_load(&cloud->busy)) return;
    recognition_job_t *job = &cloud->job;
    int answer = 0;
    unsigned clip = 0;
    if (cloud->connected() && atomic_load(cloud->requested) == job->route) {
        atomic_store(&recognition_route, job->route);
        recognizing = cloud;
        answer = cloud->recognize(job->samples + job->start, job->end - job->start, &clip);
        recognizing = NULL;
        atomic_store(&recognition_route, 0);
    }
    memset(job->samples, 0, job->count * sizeof(int16_t));
    job->answer = valid_answer(answer, clip) ? answer : 0;
    const bool has_value = (job->answer >= APP_SPEECH_VIDEO && job->answer <= APP_SPEECH_LISTEN) ||
                           job->answer == APP_SPEECH_PHOTO || job->answer == APP_SPEECH_VOLUME;
    job->clip = has_value ? clip : 0;
    atomic_store(&cloud->busy, false);
}

static void recognize_task(void *arg)
{
    speech_cloud_t *cloud = arg;
    for (;;) {
        if (ulTaskNotifyTake(pdTRUE, portMAX_DELAY)) {
            run_recognition(cloud);
        }
    }
}

speech_cloud_t *speech_cloud_open(speech_connected_t connected, speech_recognize_t recognize,
                                  const atomic_uint *requested, speech_partial_t partial)
{
    if (!connected || !recognize) {
        return NULL;
    }
    speech_cloud_t *cloud = heap_caps_aligned_calloc(16, 1, sizeof(*cloud),
                                                    MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!cloud) {
        return NULL;
    }
    atomic_init(&cloud->busy, false);
    atomic_init(&cloud->ready_clip, 0);
    cloud->connected = connected;
    cloud->recognize = recognize;
    cloud->partial = partial;
    cloud->requested = requested;
    cloud->samples = heap_caps_aligned_calloc(16, 1, SAMPLE_LIMIT * sizeof(int16_t),
                                              MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    cloud->job.samples = heap_caps_aligned_calloc(16, 1, SAMPLE_LIMIT * sizeof(int16_t),
                                                 MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!cloud->samples || !cloud->job.samples ||
        xTaskCreatePinnedToCore(recognize_task, "voice_asr", ASR_STACK_BYTES,
                                cloud, ASR_PRIORITY, &cloud->worker, 0) != pdPASS) {
        free(cloud->job.samples);
        free(cloud->samples);
        free(cloud);
        return NULL;
    }
    ESP_LOGI(CLOUD_TAG, "Command recognition worker ready");
    return cloud;
}

static void finish_partial(speech_cloud_t *cloud)
{
    if (!cloud->next_partial) return;
    cloud->next_partial = 0;
    cloud->partial(NULL, 0, cloud->route, true);
}

void speech_cloud_cancel(speech_cloud_t *cloud)
{
    if (!cloud) return;
    finish_partial(cloud);
    if (cloud->count) {
        memset(cloud->samples, 0, cloud->count * sizeof(int16_t));
    }
    cloud->count = 0;
    cloud->phase = TURN_IDLE;
}

void speech_cloud_begin(speech_cloud_t *cloud, unsigned route, bool command)
{
    if (!cloud) {
        return;
    }
    speech_cloud_cancel(cloud);
    // Latch connectivity at command start. A later outage or busy worker must
    // not grant the local detector permission to start a new recording.
    cloud->online_turn = command && cloud->connected();
    if (!cloud->online_turn) {
        return;
    }
    cloud->phase = TURN_COLLECTING;
    cloud->next_partial = cloud->partial ? PARTIAL_MIN : 0;
    cloud->route = route;
    cloud->flush = speech_echo_drained() ? DRAINED_FLUSH : FLUSH_SAMPLES;
    cloud->skip = cloud->flush;
    cloud->quiet = 0;
    cloud->peak = 0;
    cloud->first = 0;
    cloud->last = 0;
    cloud->voiced = 0;
}

// Remove DC bias before checking amplitude, then require sustained activity.
static unsigned mean_amplitude(const int16_t *pcm, size_t count)
{
    int32_t sum = 0;
    for (size_t i = 0; i < count; ++i) {
        sum += pcm[i];
    }
    int32_t dc = sum / (int32_t)count;
    uint32_t level = 0;
    for (size_t i = 0; i < count; ++i) {
        level += abs((int)pcm[i] - dc);
    }
    return (unsigned)(level / count);
}

bool speech_cloud_heard(const speech_cloud_t *cloud)
{
    return cloud && cloud->online_turn &&
           cloud->voiced >= (cloud->peak >= MIN_LEVEL ? MIN_SPEECH : SOFT_SPEECH);
}

static void detect_voice(speech_cloud_t *cloud, const int16_t *pcm, size_t count)
{
    // Allow a softer phrase only against a measured quiet background. Don't
    // accumulate isolated clicks into an utterance across the whole window.
    unsigned level = mean_amplitude(pcm, count);
    unsigned threshold = cloud->quiet >= QUIET_LEAD ? SOFT_LEVEL : MIN_LEVEL;
    if (level >= threshold) {
        if (!cloud->voiced) cloud->first = cloud->count;
        if (level > cloud->peak) cloud->peak = level;
        cloud->voiced += count;
        cloud->last = cloud->count + count;
    } else if (!speech_cloud_heard(cloud)) {
        cloud->quiet = level < QUIET_LEVEL ? cloud->quiet + count : 0;
        if (cloud->count + count - cloud->last >= BURST_GAP) {
            cloud->voiced = 0;
            cloud->peak = 0;
        }
    }
}

// Use exactly the same trimming bounds for a preview and the final ASR job.
static size_t clip_start(const speech_cloud_t *cloud)
{
    return cloud->first > PADDING ? cloud->first - PADDING : 0;
}

static size_t clip_end(const speech_cloud_t *cloud)
{
    size_t end = cloud->last + PADDING;
    return end < cloud->count ? end : cloud->count;
}

static void preview_clip(speech_cloud_t *cloud)
{
    if (!cloud->next_partial || cloud->voiced < PARTIAL_MIN ||
        cloud->count < cloud->next_partial) return;
    if (atomic_load(cloud->requested) != cloud->route || !cloud->connected()) return;
    cloud->next_partial = cloud->count + PARTIAL_INTERVAL;
    size_t start = clip_start(cloud);
    cloud->partial(cloud->samples + start, clip_end(cloud) - start, cloud->route, false);
}

static void dispatch_clip(speech_cloud_t *cloud)
{
    // The previous job (if any) has returned and wiped its buffer. Swap
    // pointers rather than copying up to five seconds of PCM on the mic task.
    int16_t *spare = cloud->job.samples;
    cloud->job = (recognition_job_t){
        .samples = cloud->samples,
        .count = cloud->count,
        .start = clip_start(cloud),
        .end = clip_end(cloud),
        .route = cloud->route,
    };
    cloud->samples = spare;
    cloud->count = 0;
    cloud->phase = TURN_SENT;
    ESP_LOGI(CLOUD_TAG, "queue_ms=%u", (unsigned)(cloud->waited * 1000 / SPEECH_RATE));
    atomic_store(&cloud->ready_clip, 0);
    atomic_store(&cloud->busy, true);
    xTaskNotifyGive(cloud->worker);
}

void speech_cloud_feed(speech_cloud_t *cloud, const int16_t *pcm, size_t count)
{
    if (cloud && (cloud->phase == TURN_QUEUED || cloud->phase == TURN_SENT)) {
        cloud->waited += count;
        return;
    }
    if (!cloud || cloud->phase != TURN_COLLECTING || !count) {
        return;
    }
    if (!cloud->connected() || atomic_load(cloud->requested) != cloud->route) {
        speech_cloud_cancel(cloud);
        if (speech_cloud_heard(cloud)) cloud->phase = TURN_LOST;
        return;
    }
    if (cloud->skip) {
        size_t skipped = count < cloud->skip ? count : cloud->skip;
        cloud->skip -= skipped;
        count -= skipped;
        pcm += skipped;
    }
    if (!count) {
        return;
    }
    if (count > SAMPLE_LIMIT - cloud->count) {
        count = SAMPLE_LIMIT - cloud->count;
    }
    memcpy(cloud->samples + cloud->count, pcm, count * sizeof(int16_t));
    detect_voice(cloud, pcm, count);
    cloud->count += count;
    size_t silence = cloud->voiced >= PHRASE_SAMPLES ? PHRASE_SILENCE : FRAGMENT_SILENCE;
    if (cloud->count == SAMPLE_LIMIT && !speech_cloud_heard(cloud)) {
        speech_cloud_cancel(cloud);
        cloud->phase = TURN_SILENT;
    } else if (cloud->count == SAMPLE_LIMIT ||
               (speech_cloud_heard(cloud) && cloud->count - cloud->last >= silence)) {
        ESP_LOGI(CLOUD_TAG, "capture_ms=%u tail_ms=%u",
                 (unsigned)((cloud->count + cloud->flush) * 1000 / SPEECH_RATE),
                 (unsigned)((cloud->count - cloud->last) * 1000 / SPEECH_RATE));
        finish_partial(cloud);
        cloud->phase = TURN_QUEUED;
        cloud->waited = 0;
        atomic_store(&pending_route, cloud->route);
    } else {
        preview_clip(cloud);
    }
}

int speech_cloud_result(speech_cloud_t *cloud, int local, unsigned *clip)
{
    if (cloud && cloud->online_turn && local == APP_SPEECH_RECORD) {
        local = APP_SPEECH_TIMEOUT;
    }
    if (!cloud || cloud->phase == TURN_IDLE) {
        return local;
    }
    if (cloud->phase == TURN_COLLECTING) return 0;
    if (cloud->phase == TURN_SILENT) {
        cloud->phase = TURN_IDLE;
        return APP_SPEECH_TIMEOUT;
    }
    // Reaching this point means real speech was captured. Do not turn a
    // provider failure into an idle timeout, or authorize a local recording.
    int fallback = local && local != APP_SPEECH_TIMEOUT ? local : APP_SPEECH_SERVICE_ERROR;
    size_t limit = cloud->phase == TURN_QUEUED ? QUEUE_LIMIT : WAIT_LIMIT;
    if (cloud->phase == TURN_LOST || cloud->waited >= limit ||
        atomic_load(cloud->requested) != cloud->route) {
        // Bound queueing and HTTP together. Never submit a cancelled turn.
        speech_cloud_cancel(cloud);
        return fallback;
    }
    if (cloud->phase == TURN_QUEUED && !cloud->connected()) {
        speech_cloud_cancel(cloud);
        return fallback;
    }
    if (cloud->phase == TURN_SENT) {
        // No inspection of job fields while the HTTP worker is writing them.
        unsigned ready = atomic_load(&cloud->ready_clip);
        if (ready) {
            cloud->phase = TURN_IDLE;
            *clip = ready;
            return APP_SPEECH_LISTEN;
        }
    }
    if (atomic_load(&cloud->busy)) return 0;
    if (cloud->phase == TURN_QUEUED) {
        dispatch_clip(cloud);
        return 0;
    }
    cloud->phase = TURN_IDLE;
    *clip = cloud->job.clip;
    if (cloud->job.answer == APP_SPEECH_TIMEOUT) return APP_SPEECH_SERVICE_ERROR;
    return cloud->job.answer ? cloud->job.answer : fallback;
}
