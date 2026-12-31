// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stdint.h>
#include "esp_log.h"
#include "esp_timer.h"

// One summary per movie, no work on the audio-only path and no per-frame
// logging in the playback loop. All timings are wall time, including preemption.
typedef struct {
    int64_t request_us, open_us, read_us;
    unsigned frames, queued_ms, first_ms;
    unsigned max_read_ms, max_decode_ms, max_publish_ms, max_write_ms;
} video_timing_t;

static inline int64_t video_start(const video_timing_t *v)
{
    return v->request_us ? esp_timer_get_time() : 0;
}

static inline int64_t video_interval(int64_t start, unsigned *maximum_ms)
{
    if (!start) return 0;
    int64_t elapsed = esp_timer_get_time() - start;
    unsigned ms = (unsigned)(elapsed / 1000);
    if (ms > *maximum_ms) *maximum_ms = ms;
    return elapsed;
}

static inline void video_report(const char *tag, const video_timing_t *v)
{
    if (!v->request_us) return;
    ESP_LOGI(tag, "video frames=%u queued_ms=%u open_ms=%u first_ms=%u read_ms=%u "
             "max_read_ms=%u max_decode_ms=%u max_publish_ms=%u max_write_ms=%u",
             v->frames, v->queued_ms, (unsigned)(v->open_us / 1000), v->first_ms,
             (unsigned)(v->read_us / 1000), v->max_read_ms, v->max_decode_ms,
             v->max_publish_ms, v->max_write_ms);
}
