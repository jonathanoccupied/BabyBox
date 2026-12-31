// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "port.h"

// Owned by the controller for this boot. No writes to flash on each pause.
enum { MUSIC_HISTORY=16 };
typedef struct {
    unsigned clip,ms;
    int track;
    char asset[33];
} song_mark_t;
typedef struct {
    song_mark_t current, marks[MUSIC_HISTORY];
    unsigned count, focus, duration_ms;
} music_history_t;

toy_t music_transition(music_history_t *history,toy_t old,action_t action,toy_t next);
unsigned music_saved_ms(const music_history_t *history,unsigned clip,const app_link_audio_t *info);
