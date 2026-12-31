// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "music_resume.h"
#include "captions/caption.h"

enum { ROW_X=12, ROW_Y=16, ROW_H=108, ROW_W=456, ROW_PITCH=116, ROW_RADIUS=24 };
typedef struct {
    app_link_audio_t info;
    unsigned checked, position;
    bool loaded, active, paused;
} audio_row_t;
typedef struct {
    const caption_t *font;
    music_history_t music;
    unsigned clip, token, start_ms;
    bool song;
    bool paused, ended;
} audio_player_t;
bool audio_row(audio_row_t *row,const audio_player_t *player,unsigned i,unsigned clip,
               bool voice,uint16_t *pixels,bool init);
