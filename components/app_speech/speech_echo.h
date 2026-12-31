// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "speech_models.h"

enum { REFERENCE_SAMPLES = SPEECH_RATE * 192 / 1000 };

typedef struct {
    unsigned sequence;
    size_t stale;
    int16_t samples[REFERENCE_SAMPLES];
} speech_echo_t;

// Odd generations enable wake detection, even ones disable it.
unsigned speech_wake_gate(void);

// Mic task only. Consume a recent 100 ms run of complete silent speaker blocks.
bool speech_echo_drained(void);

// Mic task only. Filter a private local recognition frame, never a recording or ASR buffer.
void speech_echo_filter(speech_echo_t *echo, int16_t *mic, size_t count);
