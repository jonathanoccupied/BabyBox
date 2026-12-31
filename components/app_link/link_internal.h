// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>
#include "asr_result.h"
#include "volc_voice.h"

bool link_speak(const char *text,int64_t deadline,bool (*active)(void),volc_output_t *out);

bool link_agent_enabled(void);
typedef enum { DIALOGUE_AGENT, DIALOGUE_PREVIEW, DIALOGUE_FINAL } dialogue_kind_t;
int link_dialogue_post(dialogue_kind_t kind,const void *body,size_t len,char *out,size_t capacity,
                       int64_t deadline,bool (*active)(void));
void captions_start(void);
void caption_set(const char *text);
void caption_progress(const char *text,size_t bytes,size_t total,bool complete);
asr_result_t agent_transcribe_result(const int16_t *pcm,size_t count,int64_t end,
                                     bool (*active)(void),char *dst,size_t capacity);
bool agent_transcribe(const int16_t *pcm,size_t count,int64_t end,bool (*active)(void),
                      char *dst,size_t capacity);
int agent_turn(const char *text,unsigned session,int64_t deadline,bool (*active)(void),
               unsigned *clip,char *answer,size_t cap);

int link_parse_reply(const char *data, size_t len, unsigned *clip);
bool link_prepare_key(bool allow_create);
const char *link_key_hex(void);
int link_card_download(const char *path,void *dst,size_t capacity);
bool link_video_busy(void);
void audio_cards_start(void);
void audio_card_sync(bool disk);
bool audio_card_step(void);
bool audio_card_warm_step(void);
bool recording_owner_digest(uint8_t owner[32]);
bool recording_id(unsigned ordinal,char id[33]);
int link_download(const char *path, void *dst, size_t capacity);
bool link_fetch(const char *path,size_t size,bool (*consume)(const void *,size_t));
bool link_playing(void);
bool link_upload_recording(const char *id,const void *pcm,size_t bytes);
void recording_sync_step(bool disk);
// Report only an exact success receipt, a permanent rejection or a retry.
enum { LEARN_RETRY=0, LEARN_SAVED=200, LEARN_INVALID=400, LEARN_CONFLICT=409 };
int link_upload_learning(const char *body, size_t bytes);
void learning_sync_step(bool disk);
// Render task only, under exclusive shutdown ownership.
bool learning_shutdown_ready(bool disk);
// Media worker only. Temporarily disable modem sleep for a live /play/ request.
void link_wifi_stream(bool active);
int link_setup(void *dst, size_t capacity);
bool reply_open(unsigned clip);
int reply_read(void *dst, size_t bytes);
void reply_close(void);
// Read just the first bounded packet of an asset-versioned movie.
size_t link_preview(const char *path,void *dst,size_t capacity);
void thumbnails_start(void);
