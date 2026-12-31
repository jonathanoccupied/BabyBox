#pragma once

#include "driver/jpeg_decode.h"
#include "media_core.h"

typedef struct {
    jpeg_decoder_handle_t engine;
    uint8_t *input;
    uint16_t *pixels;
    size_t capacity;
} media_video_t;

esp_err_t media_video_decode(media_video_t *video, const media_frame_t *frame);
