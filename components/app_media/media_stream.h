// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "media_core.h"
#include "video_timing.h"

enum {
    QUANTUM_MS = 25,
    PCM_BYTES_PER_MS = SAMPLE_RATE / 1000 * sizeof(int16_t),
    PACKET_UNIT_MS = FRAME_AUDIO_20 / PCM_BYTES_PER_MS,
};

typedef enum { STOP, PLAY, MOVIE, MESSAGE, RECORD, FINISH, FINISH_ON_WAKE, CONTROL } operation_t;

// The single command producer publishes the selection and its pause bit together.
#define PAUSE_BIT 1u

typedef struct {
    operation_t op;
    unsigned token;
    const uint8_t *data;
    size_t length;
    int index;
    unsigned clip;
    bool (*open_clip)(unsigned);
    bool (*open_music)(unsigned, unsigned, unsigned *);
    int (*read_clip)(void *, size_t);
    void (*close_clip)(void);
    bool audio_only, music;
    unsigned start_ms;
    unsigned selection;
    int64_t requested_us;
} command_t;

typedef struct {
    command_t item;
    video_timing_t timing;
    const uint8_t *frame_pcm;
    size_t pending;
    size_t drain;
    uint64_t samples;
    size_t received;
    size_t target;
    unsigned skip_ms;
    bool seen_frame, paused;
} stream_t;

// Packet lengths include different JPEG sizes. Advance only by the PCM duration.
static inline void queue_frame_pcm(stream_t *stream, const media_frame_t *frame)
{
    const unsigned duration = frame->pcm_size / PCM_BYTES_PER_MS;
    const unsigned skip = stream->skip_ms < duration ? stream->skip_ms : duration;
    stream->skip_ms -= skip;
    stream->frame_pcm = frame->pcm + skip * PCM_BYTES_PER_MS;
    stream->pending = frame->pcm_size - skip * PCM_BYTES_PER_MS;
    // EOF during a seek must fail unless some playable PCM was reached.
    if (stream->pending) stream->seen_frame = true;
}
