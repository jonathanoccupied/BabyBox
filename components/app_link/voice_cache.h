// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "app_link.h"

typedef struct voice_cache voice_cache_t;
voice_cache_t *voice_cache_start(void);
// The preview worker supplies the authorized asset or verified recording ID.
bool voice_cache_get(voice_cache_t *cache,bool local,const char *id,app_link_audio_t *out);
void voice_cache_put(voice_cache_t *cache,bool local,const char *id,const app_link_audio_t *info);
// The sync task alone reads and checkpoints the NAND file.
void voice_cache_sync(voice_cache_t *cache);
