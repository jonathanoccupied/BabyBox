// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Call once after nvs_flash_init(). Starts Wi-Fi, with optional studio sync.
void app_link_start(void);
// Render task only, after stopping user activity. Try to exclude background
// storage and flush a mounted volume. Retry later on false. On success call
// cancel exactly once if the board stays powered.
bool app_link_begin_shutdown(void);
void app_link_cancel_shutdown(void);
// Invalidate short-term chat and speech replay when leaving a conversation.
void app_link_end_dialogue(void);
// Nonblocking snapshots. Intermediate speech never executes a command.
void app_link_set_device_state(unsigned screen,unsigned clip);
unsigned app_link_caption(char *dst,size_t capacity);
void app_link_partial(const int16_t *pcm,size_t count,unsigned route,bool final);
// Fast, thread-safe readiness check. Does not probe the NAS.
bool app_link_online(void);
// Station has an address, even when the clock or cloud is unavailable.
bool app_link_connected(void);
// Catalog kinds are independent of speech command IDs.
enum { APP_VIDEO=2, APP_MUSIC=3, APP_VOICE=4, APP_IMAGE=23 };
// UI task. Copies visible IDs, or selects the next/previous ID in this category.
unsigned app_link_items(unsigned kind, unsigned *ids, unsigned capacity);
unsigned app_link_item(unsigned kind, unsigned current, int delta);
// Selection only. Snapshot the music version under the same short lock as app_link_item.
bool app_link_music_asset(unsigned clip,char asset[33]);
typedef struct {
    char title[145],text[193],format[12];
    char asset[33]; // Immutable catalog version, empty for private recordings.
    unsigned ms;
    uint8_t peaks[48];
} app_link_audio_t;
// Render thread only. A miss schedules work and may still return partial fields.
// Borrow a completed photo until the next call. Both functions avoid I/O.
bool app_link_audio(unsigned clip,app_link_audio_t *out);
const uint16_t *app_link_photo(unsigned clip);
// Schedule a low-priority tile without dropping the last borrowed image.
void app_link_preload(unsigned clip);
// Snapshot selection for the render task. Returns zero for an empty movie list.
unsigned app_link_movie(unsigned current,int delta);
// Render task only. Borrowed until the next call. Missing previews are
// queued for the background worker. Rows contain 224 native RGB565 pixels.
const uint16_t *app_link_thumbnail(unsigned clip);
// Copy visible movie IDs in catalog order under one lock. Returns IDs written.
unsigned app_link_movies(unsigned *ids, unsigned capacity);
// Compare for equality only. Covers connectivity, visible order and asset changes.
unsigned app_link_gallery_revision(void);

// Register once before starting recognition. Called on its worker immediately
// before synthesizing spoken answers, never for a media selection or replay.
void app_link_on_reply_start(void (*notify)(void));

// Register before startup. The recognition worker calls this after PCM prefill.
// True hands the route to the player while synthesis continues.
void app_link_on_reply_ready(bool (*notify)(unsigned clip));

// Recognition worker polls this to stop superseded synthesis on interruption.
void app_link_on_turn_active(bool (*active)(void));

// Blocking request. One recognition worker. 16 kHz mono, count is in samples.
// Returns 0 on failure and sets *clip to zero unless action 2, 3 or 4 has a selected clip.
int app_link_recognize(const int16_t *samples, size_t count, unsigned *clip);

// Only app_media's single streaming worker may call these functions.
// A successful open always requires a close. Reads return >0 bytes, 0 EOF or -1.
bool app_link_open(unsigned clip);
// Music only. Returns a complete packet boundary at or before start_ms
// in *skipped_ms (required). The worker discards the remaining audio.
// A cold stream or NAND file starts at zero and uses normal read/close.
bool app_link_open_music(unsigned clip, unsigned start_ms, unsigned *skipped_ms);
int app_link_read(void *dst, size_t bytes);
// Suspend the Wi-Fi playback policy while paused. Local sources are unaffected.
void app_link_stream_pause(bool paused);
void app_link_close(void);

#ifdef __cplusplus
}
#endif
