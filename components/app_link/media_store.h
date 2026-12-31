// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdbool.h>
#include <stddef.h>

// Single sync task owns startup, snapshots, pruning and one pending download.
// Budget includes already cached packages. No filesystem is formatted here.
bool media_store_start(void);
size_t media_store_budget(void);
// Returns the payload length without a terminator. Adds a NUL if room permits.
int media_store_load(char *json, size_t capacity);
bool media_store_save(const char *json, size_t bytes);
// Sync task only. Binary voice metadata from 1 byte through 400 KiB.
// Load returns bytes, -1 for absent/invalid data or arguments, and -2 for
// unavailable storage or I/O errors. Ignore dst on failure and retry -2
// before replacing the cache. Save is atomic. The caller checks ownership.
int media_store_voice_load(void *dst, size_t capacity);
bool media_store_voice_save(const void *src, size_t bytes);
// Same return values and ownership as the voice snapshot. Separate files for
// the answer outbox (64 KiB) and the current deck (512 KiB + owner digest).
int media_store_learning_load(bool deck, void *dst, size_t capacity);
bool media_store_learning_save(bool deck, const void *src, size_t bytes);
void media_store_prune(bool (*keep)(const char *asset, size_t bytes, void *context), void *context);
bool media_store_has(const char *asset, size_t bytes);
// Background worker only. Copy the first complete video packet (length word,
// PCM and JPEG) from a published asset. Playback takes priority. On failure,
// *bytes is zero and dst may contain an incomplete packet.
bool media_store_preview(const char *asset, void *dst, size_t capacity, size_t *bytes);
bool media_store_begin(const char *asset, size_t bytes);
bool media_store_write(const void *chunk, size_t length);
// Every successful begin requires one finish. Passing false discards the
// temporary download. Commit requires the exact byte count and a clean flush.
bool media_store_finish(bool commit);

// One independent player pins the selected file until close, including pauses.
bool media_store_open(const char *asset, size_t size);
int media_store_read(void *dst, size_t bytes);
void media_store_close(void);
