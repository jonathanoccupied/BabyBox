// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stdatomic.h>
#include "app_speech.h"

typedef struct speech_cloud speech_cloud_t;
typedef bool (*speech_connected_t)(void);
typedef int (*speech_recognize_t)(const int16_t *, size_t, unsigned *);
typedef void (*speech_partial_t)(const int16_t *, size_t, unsigned, bool);

speech_cloud_t *speech_cloud_open(speech_connected_t connected, speech_recognize_t recognize,
                                  const atomic_uint *requested, speech_partial_t partial);
void speech_cloud_cancel(speech_cloud_t *cloud);
void speech_cloud_begin(speech_cloud_t *cloud, unsigned route, bool command);
void speech_cloud_feed(speech_cloud_t *cloud, const int16_t *pcm, size_t count);
int speech_cloud_result(speech_cloud_t *cloud, int local, unsigned *clip);
bool speech_cloud_pending(unsigned route);
// Capture task only. A read fault after sufficient speech needs audible recovery.
bool speech_cloud_heard(const speech_cloud_t *cloud);
