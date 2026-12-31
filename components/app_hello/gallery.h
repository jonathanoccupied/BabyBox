// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "port.h"
#include "audio_rows.h"

enum { GALLERY_LIMIT=256, GALLERY_SIZE=4, GALLERY_TOP=12, GALLERY_HEIGHT=HEIGHT-GALLERY_TOP };

typedef struct {
    unsigned ids[GALLERY_LIMIT], count, local;
    action_t kind;
} gallery_list_t;

typedef struct {
    gallery_list_t *list;
    unsigned first, loaded;
    audio_row_t *rows;
    audio_player_t *player;
} gallery_sheet_t;

// The render task owns both catalog snapshots and borrows the video frame pair.
// Vertical neighbors share the same ID list. Horizontal neighbors use distinct ones.
typedef struct {
    audio_player_t player;
    audio_row_t rows[2][4];
    gallery_list_t lists[2];
    gallery_sheet_t page, incoming;
    unsigned refreshed, started, revision, duration;
    int direction, offset, origin;
    bool commit, spare_valid, horizontal;
} gallery_t;

void gallery_open(gallery_t *gallery,action_t kind,uint16_t *pixels,unsigned now,bool restore);
bool gallery_player(gallery_t *g,toy_t state,uint16_t *pixels,bool focus);
bool gallery_refresh(gallery_t *gallery,uint16_t *pixels,unsigned now);
bool gallery_drag(gallery_t *gallery,uint16_t *pixels,uint16_t *spare,int delta,
                  bool horizontal,bool pressed,unsigned now);
bool gallery_step(gallery_t *gallery,uint16_t **pixels,uint16_t **spare,unsigned now);
void gallery_mark(const gallery_t *gallery,uint16_t *pixels,unsigned clip,bool pressed);
// Playback only, while gallery buffers are idle. Wraps across real local and
// published remote recordings without including the bundled example.
unsigned gallery_voice_item(gallery_t *gallery,unsigned current,int delta);
unsigned gallery_hit(const gallery_t *gallery,int x,int y);
void gallery_draw(const esp_gsp_canvas_surface_t *r,const gallery_t *g,
                  const uint16_t *pixels,const uint16_t *spare);
