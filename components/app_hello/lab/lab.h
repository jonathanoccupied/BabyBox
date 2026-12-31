// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "audio.h"

// All positions use native 480 x 480 screen pixels, downward positive.
typedef enum { LAB_MENU, LAB_BALL, LAB_WATER, LAB_BALANCE, LAB_SHADOW, LAB_ENGINEER } lab_page_t;
// Scratch storage belongs to one experiment. All fields reset on retry.
typedef struct {
    int v[40];
    float f[24];
    int roll,pitch,turn,compass;
    bool pulse;
    unsigned ticks;
} world_t;

typedef struct {
    bool enabled, alternate, handed, prompt, save, incompatible, save_failed;
    unsigned idle;
    int start, last_start, last_peak;
    uint32_t card;
} family_t;

typedef struct {
    family_t family;
    world_t world;
    lab_page_t page;
    unsigned last_ms, elapsed_ms, remainder, attempts;
    bool held, active, sound_error;
    int origin_x, origin_y, last_x, last_y;
    int drag; // 0 idle. Ball, block stack or rabbit: 1. Water: 1 wood, 2 stone, 3 duck.
    // Ball rolling on the track. Center starts at (91,155) or (158,282).
    float x, y, vx, peak_x, peak_y;
    bool high, rang;
    // Objects indexed as wood, stone, duck. A nonpositive y is still in the tray.
    float water_y[3], water_v[3];
    unsigned splash[3];
    // Level board pivot (240,244), equal-weight blocks on each side.
    int blocks[2], arm[2]; // left, right. Positive pixel distances. 0..2 blocks each.
    float angle, speed; // degrees clockwise, degrees/second
    int rabbit_x; // 155..304 along the beam at y=250
    int shadow_height; // full projected height at x=381
    lab_cue_t cue;
    int initial_height; // Shadow height at touch-down, before any drag frames.
    bool moved; // Once a drag, the same contact cannot become a tap again.
    // Per-visit variation, with retries keeping the same puzzle.
    int level;
    unsigned variant, next_variant[6];
    uint32_t completed[6];
    bool picker,journey,hint;
    int sheet;
    bool solved, motion_latch;
    int tilt; // -100 left through +100 right
    int star_count, star_x[2];
    unsigned stars; // bit per collected star on the track
    int tray[3], cargo[3], target_item; // tray column -> wood (0), stone (1), duck (2)
    int water_pending; // Last dropped item + 1. Rocking the water never replays its prompt.
    int target_height; // goal silhouette in pixels
    int moving_side, move_fraction;
} lab_t;

void lab_family(lab_t *lab,unsigned now,uint32_t card);
void lab_open(lab_t *lab,unsigned now);
void lab_open_seed(lab_t *lab,unsigned now,unsigned seed);
void lab_prepare(lab_t *lab,unsigned seed);
void lab_welcome(lab_t *lab,unsigned now);
void lab_motion(lab_t *lab,int tilt); // UI task, signed percent. Zero to stop.
float lab_path_y(const lab_t *lab,float x); // center of the current level's ball
int lab_item_x(const lab_t *lab,int item);
int lab_waterline(const lab_t *lab,int x); // water surface before ripples
bool lab_tick(lab_t *lab,unsigned now);
bool lab_pointer(lab_t *lab,int x,int y,bool pressed,unsigned now);
bool lab_back(lab_t *lab,unsigned now); // false when Back leads home
void lab_story(uint16_t *pixels);
void lab_draw(const lab_t *lab,uint16_t *pixels);
float lab_track_y(float x); // center locus of a ball of radius 39
