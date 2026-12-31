// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "art.h"

typedef enum { WORLD_DOWN, WORLD_MOVE, WORLD_UP } world_event_t;

#define LAB_WORLD_API(name) \
    void name##_init(lab_t *s); \
    void name##_touch(lab_t *s,int x,int y,world_event_t event); \
    void name##_step(lab_t *s); \
    void name##_draw(const lab_t *s,canvas_t p)
LAB_WORLD_API(ball);
LAB_WORLD_API(water);
LAB_WORLD_API(force);
LAB_WORLD_API(light);
LAB_WORLD_API(engineer);
#undef LAB_WORLD_API

typedef struct {
    void (*init)(lab_t *);
    void (*touch)(lab_t *,int,int,world_event_t);
    void (*step)(lab_t *);
    void (*draw)(const lab_t *,canvas_t);
} experiment_t;
extern const experiment_t experiments[6];
