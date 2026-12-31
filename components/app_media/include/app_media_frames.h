// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdbool.h>
#include <stdint.h>

// Latest-frame mailbox. The caller serializes these short operations with one
// mutex. Decoder output, mailbox back and each renderer slot are disjoint DMA
// allocations. Only successful publications/takes transfer their ownership.
typedef struct {
    unsigned received, displayed, overwritten;
    unsigned selected_ms, first_ms, last_ms, max_gap_ms, last_ui_ms, max_ui_gap_ms;
} app_media_frame_stats_t;

typedef struct {
    uint16_t *back;
    unsigned token;
    bool ready, active;
    app_media_frame_stats_t stats;
} app_media_frames_t;

static inline void app_media_frames_select(app_media_frames_t *slots, unsigned token, unsigned now)
{
    *slots = (app_media_frames_t){
        .back = slots->back, .token = token, .active = true, .stats.selected_ms = now,
    };
}

static inline void app_media_frames_publish(app_media_frames_t *slots, uint16_t **decoder,
                                            unsigned token, unsigned now)
{
    if (!slots->active || slots->token != token || !slots->back) return;
    app_media_frame_stats_t *stats = &slots->stats;
    unsigned gap = now - stats->last_ms;
    if (!stats->received) stats->first_ms = now;
    else if (gap > stats->max_gap_ms) stats->max_gap_ms = gap;
    stats->last_ms = now;
    stats->received++;
    if (slots->ready) stats->overwritten++;
    uint16_t *reusable = slots->back;
    slots->back = *decoder;
    *decoder = reusable;
    slots->ready = true;
}

static inline bool app_media_frames_take(app_media_frames_t *slots, uint16_t **renderer, unsigned now)
{
    if (!slots->ready || !renderer || !*renderer) return false;
    app_media_frame_stats_t *stats = &slots->stats;
    unsigned gap = now - stats->last_ui_ms;
    if (stats->displayed && gap > stats->max_ui_gap_ms) stats->max_ui_gap_ms = gap;
    stats->last_ui_ms = now;
    stats->displayed++;
    uint16_t *reusable = *renderer;
    *renderer = slots->back;
    slots->back = reusable;
    slots->ready = false;
    return true;
}
