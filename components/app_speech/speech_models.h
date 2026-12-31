// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "app_speech.h"

enum {
    SPEECH_RATE = 16000,
    SPEECH_BLOCK = 320,
    SPEECH_CAPACITY = 1024,
};

typedef struct speech_models speech_models_t;

speech_models_t *speech_models_open(void);
void speech_models_reset(speech_models_t *models, int mode);
size_t speech_models_samples(const speech_models_t *models, int mode);
int speech_models_detect(speech_models_t *models, int mode, int16_t *input);
