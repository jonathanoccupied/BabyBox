// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

enum { ROUND_SIZE=3, DECK_LIMIT=12, DECK_BYTES=512*1024, CUE_COUNT=13 };
typedef struct { const uint8_t *bytes; unsigned len; } phrase_t;
typedef struct { phrase_t parts[5]; unsigned count; } reading_cue_t;
typedef struct {
    const char *word;
    const uint8_t *paths;
    unsigned length, strokes;
    bool review;
    phrase_t sound;
} card_t;
typedef enum { LEARN, CHOOSE, REWARD, WRITE, READY, COLLECT } phase_t;
typedef struct {
    card_t cards[DECK_LIMIT];
    phrase_t cues[CUE_COUNT];
    uint8_t *remote;
    const uint8_t *starter;
    unsigned starter_size, count, offset, index, distractor, revision;
    unsigned since, frame, praise, retry, seed, rounds;
    phase_t phase;
    bool right, hint, unsaved, sound_error, exploring;
} lesson_t;

// UI task owns the whole lesson. Deck bytes remain immutable until next round.
bool lesson_open(lesson_t *g,const uint8_t *src,size_t len);
bool lesson_pack(lesson_t *g,const uint8_t *src,size_t len);
bool lesson_start(lesson_t *g,unsigned now);
const card_t *lesson_card(const lesson_t *g);
bool lesson_tap(lesson_t *g,int x,int y,unsigned now);
bool lesson_rows(const lesson_t *g);
bool lesson_step(lesson_t *g,unsigned now);
unsigned lesson_progress(const lesson_t *g);
void lesson_draw(const lesson_t *g,uint16_t *pixels,unsigned now);
void lesson_dispose(lesson_t *g);
size_t reading_pcm(const reading_cue_t *cue,int16_t **out);
bool port_read_aloud(const reading_cue_t *cue);
const uint8_t *port_explore(size_t *length);
const uint8_t *port_course(size_t *length);
const uint8_t *port_pictures(size_t *length);
