// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "lab.h"

enum { FAMILY_RETRY=82, FAMILY_PASS=398, FAMILY_ROW=404, FAMILY_BEAR_Y=169 };
bool family_pointer(lab_t *g,int x,int y,bool pressed,unsigned now);
void family_step(lab_t *g);
void family_scene(const lab_t *g,uint16_t *p);
void family_controls(const lab_t *g,uint16_t *p);

static inline bool family_replay(const lab_t *g)
{
    return g->page==LAB_BALL && g->family.handed && (g->family.card&255);
}
