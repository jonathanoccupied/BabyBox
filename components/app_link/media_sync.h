// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdbool.h>
#include <stddef.h>

// Called once by the Wi-Fi owner. The background task owns all downloads.
void media_sync_start(void);

// Resolve locally against the last complete directory. Empty query selects
// a cached title first. Returns kind (2/3/4), 20 missing or 21 ambiguous.
int media_select(int kind, const char *query, unsigned *clip);

// A tie between distinct titles asks for clarification. Identical names play
// the first entry immediately. Both keep their original order across syncs.
// The conversation owner expires this state and clears it on session change.
bool media_has_choices(void);
void media_clear_choices(void);
// Returns 0 if unrelated or no choices, kind on success, 20 for an unavailable
// or out-of-range selection. No catalog text leaves the device.
int media_followup(const char *spoken, unsigned *clip);

// One playback worker, no filesystem I/O. Forward only media response bytes.
// An empty asset denotes a legacy server. Never store unversioned bytes directly.
void media_capture_begin(unsigned clip, const char *asset, size_t size);
void media_capture_write(const void *src, size_t bytes);
void media_capture_end(bool eof);
unsigned media_audio_label(unsigned clip,char *name,size_t cap,char asset[33]);
void media_photo_seen(unsigned clip,const char *asset,const void *data,size_t bytes);
unsigned media_audio_tile(unsigned clip);

// Snapshot one item's NUL-terminated 32-byte hex asset and NAND availability.
// *bytes is the input capacity and output PSRAM prefix length. Use NULL and
// zero for metadata only. No filesystem access or playback cursor changes.
bool media_thumb_source(unsigned clip, char *asset, size_t cap, void *dst,
                        size_t *bytes, bool *stored);

// The media worker asks before opening a clip. Prefer HTTPS only for a
// live, NAND-only video. A complete stream can also populate PSRAM.
bool media_prefer_stream(unsigned clip);

// Exclusively used by the media worker. Open pins the bytes through close,
// even when a later sync removes the clip. A miss leaves streaming available.
bool media_cached_open(unsigned clip);
// Playback owner only, immediately after open and before any prefetch.
// Advance over complete PSRAM music packets, returning elapsed milliseconds.
unsigned media_cached_seek_music(unsigned start_ms);
// True for a pinned NAND file. PSRAM clips can be read synchronously.
// A single prefetch task may take over reads until joined before close.
bool media_cached_needs_prefetch(void);
int media_cached_read(void *dst, size_t bytes);
void media_cached_close(void);
