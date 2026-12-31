// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Wire order in media/lab.bin. Keep in sync with tools/lab/make_audio.py.
typedef enum {
    LAB_WELCOME, LAB_ROLL, LAB_POND, LAB_SCALE, LAB_LIGHT, LAB_HIGHER, LAB_DING,
    LAB_FLOAT, LAB_SINK, LAB_TILT, LAB_LEVEL, LAB_BIG, LAB_SMALL, LAB_CUE_COUNT
} lab_cue_t;

// Called by the UI task. Returns false if the cue could not be queued.
bool lab_say(lab_cue_t cue);
bool lab_chime(void);
// One short action per group of three advanced levels. Missing audio is nonfatal.
bool lab_say_hint(unsigned index);
bool lab_say_story(unsigned index);
// Cancel queued and playing narration when the next cue is unavailable.
void port_stop_narration(void);
const uint8_t *port_story_audio(size_t *bytes);
const uint8_t *port_lab_hints(size_t *bytes);
// The host and board each lend a read-only pack until shutdown.
const uint8_t *port_lab_audio(size_t *bytes);
