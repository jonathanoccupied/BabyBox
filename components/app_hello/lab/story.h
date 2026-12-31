// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum { STORY_NONE, STORY_HOME, STORY_PREVIOUS, STORY_SPEAK, STORY_LEFT, STORY_RIGHT } story_hit_t;
typedef struct {
    unsigned stage,path,frame,changed;
    story_hit_t pressed;
    bool active,failed;
} story_t;

void story_begin(story_t *s,unsigned now);
bool story_tick(story_t *s,unsigned now);
bool story_choose(story_t *s,story_hit_t hit,unsigned now);
story_hit_t story_hit(const story_t *s,int x,int y);
unsigned story_prompt(const story_t *s);
void story_art(uint16_t *pixels,unsigned stage,unsigned path,unsigned frame,int pressed);
