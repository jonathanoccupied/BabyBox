// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "esp_gsp.h"
#include "toy.h"
#include <stddef.h>
#include <stdint.h>

enum { CAPTION_COLUMNS=16, CAPTION_LINES=2 };
typedef struct {
    const uint8_t *glyph[CAPTION_COLUMNS];
    unsigned used;
} caption_line_t;

// The UI owns the layout. Glyph pointers refer to immutable memory-mapped data.
typedef struct {
    const uint8_t *font;
    unsigned count, revision, token, lines, sampled;
    caption_line_t rows[CAPTION_LINES];
    const char *prompt;
    bool child, active;
    char text[1024];
} caption_t;

void caption_init(caption_t *caption);
bool caption_update(caption_t *caption,toy_t state,unsigned now);
void caption_draw(const caption_t *caption,const esp_gsp_canvas_surface_t *surface);

typedef enum { LABEL_REGULAR, LABEL_BOLD, LABEL_TIME } label_style_t;
enum { TIME_DIGIT=13, TIME_COLON=8 };

// Draw a bounded, single-line gallery label using the same immutable atlas.
int caption_label(const caption_t *font,uint16_t *pixels,int x,int y,int width,int size,
                  const char *text,uint16_t color,uint16_t background,label_style_t style);
