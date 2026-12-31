// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "captions/caption.h"
#include <stdbool.h>

typedef struct { int volume,brightness,timeout; } preferences_t;
typedef struct {
    preferences_t value;
    unsigned activity,discharge_since,checked,check_delay;
    int target,last_tilt;
    bool pending,visible,wifi,online,error,asleep,discharging;
} settings_t;

preferences_t prefs_load(void);
bool prefs_apply(preferences_t value,bool save);
bool prefs_online(void);
bool prefs_network(void);
bool prefs_key(void);
bool prefs_display(bool on);
bool prefs_discharging(void);
void prefs_shutdown(void);
// The UI calls prefs_tilt once per frame, then consumes the same sample.
// All axes are signed percentages. Positive is right / down / clockwise.
typedef struct { int pitch,turn,compass; bool pulse; } motion_sample_t;
int prefs_tilt(bool active);
motion_sample_t prefs_motion(bool compass_active);
unsigned prefs_seed(void);

void settings_draw(const settings_t *s,uint16_t *p,const caption_t *font);
bool settings_contact(settings_t *s,int x,int y,bool pressed);
bool settings_wake(settings_t *s,unsigned now);
void settings_idle(settings_t *s,unsigned now,bool busy,bool keep_power);
