// SPDX-License-Identifier: Apache-2.0
// GSP render-task state. Private to the native scene controller.
#pragma once
#include "app_hello.h"
#include "port.h"
#include "gallery.h"
#include "reading/game.h"
#include "captions/caption.h"
#include "lab/lab.h"
#include "lab/story.h"
#include "settings.h"

typedef struct {
    unsigned started,duration;
    int origin,drag;
    screen_t from;
    bool laboratory;
    bool active;
} page_t;

typedef struct {
    int offset, origin, direction;
    unsigned started;
    bool ready, waiting, moving;
} film_t;

typedef struct {
    int x, y;
    action_t hit;
    unsigned started, marked;
    bool down, moved, outside, horizontal, locked, back;
} gesture_t;

typedef enum { HIDDEN, SPEAKING, LISTENING, THINKING } pose_t;
typedef struct {
    const uint16_t *image; // Only the most recent successfully acquired frame.
    pose_t pose;
    unsigned since, sampled, index, held_since;
    bool retry, preparing;
} bear_t;

struct app_hello {
    esp_gsp_handle_t ui;
    toy_t state;
    void *timer;
    uint16_t *pixels, *spare;
    unsigned entered, last_blink, last_tap, revealed;
    bool started, has_tapped, controls, ignore_press, bear_canvas, return_to_ask;
    bear_t bear;
    caption_t caption;
    gesture_t gesture;
    page_t page;
    film_t film;
    gallery_t gallery;
    lesson_t lesson;
    lab_t lab;
    story_t story;
    settings_t settings;
    uint32_t awards[6],family_card;
    int last_pitch;
    unsigned unsaved_awards;
    uint32_t visible;
};

void controller_paint(struct app_hello *c,unsigned now);
void controller_home(struct app_hello *c);
void redraw_activity(struct app_hello *c);
void activity_lab(struct app_hello *c,action_t enter);
void story_draw(const story_t *s,const caption_t *font,uint16_t *pixels);
void activity_touch(struct app_hello *c,int x,int y,bool pressed);
bool activity_tick(struct app_hello *c,unsigned now);
