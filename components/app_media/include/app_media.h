#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { APP_MEDIA_FRAME_SIDE = 480, APP_THUMB_WIDTH = 224, APP_THUMB_HEIGHT = 224,
       APP_THUMB_PACKET = 196608 + 4 + 3200 };
// Decode exactly one packet into a 224 x 224 native RGB565 thumbnail. The
// caller owns the output and runs outside the render and playback tasks.
bool app_media_thumbnail(const uint8_t *data, size_t length, uint16_t *output);

// Worker-only, nonblocking decoder acquisition. Copy a complete native
// RGB565 480 x 480 frame to the caller's own buffer on success.
bool app_media_photo(const uint8_t *data, size_t length, uint16_t *output);

enum {
    APP_MEDIA_DONE = 1,
    APP_MEDIA_SAVED = 2,
    APP_MEDIA_EMPTY = 3,
    APP_MEDIA_ERROR = 4,
    APP_MEDIA_FINISH_REQUEST = 5,
};

/* Optional before startup. The worker lends each outgoing mono PCM block for
 * the duration of this callback. Count is in samples at 16 kHz. */
void app_media_set_reference(void (*reference)(const int16_t *, size_t));

/* Optional before startup. The media worker reports actual pause transitions
 * for an open stream. Cancellation closes it without a synthetic resume. */
void app_media_set_stream_pause(void (*notify)(bool paused));

/* Call once before starting the mic. Each borrowed native RGB565 frame is
 * 480 × 480 pixels, stride 480 pixels, and valid only until the callback returns. */
esp_err_t app_media_start(void (*event)(int kind, unsigned token),
                          void (*frame)(const uint16_t *rgb565, unsigned token));

/* Zero-copy alternative to app_media_start. Exchange *pixels with an exclusively
 * owned app_media_alloc_frame() slot, or leave it untouched to drop this frame.
 * After return the worker immediately owns the returned slot. Never pass an
 * ordinary malloc buffer, NULL or a buffer still in use by a renderer. */
typedef void (*app_media_exchange_t)(uint16_t **pixels, unsigned token);
uint16_t *app_media_alloc_frame(void);
esp_err_t app_media_start_exchange(void (*event)(int kind, unsigned token),
                                   app_media_exchange_t exchange);

/* Last confirmed speaker level. The power-on default is 80. */
unsigned app_media_volume(void);
/* Queue a level from 1 to 85. Latest request wins. Returns false on
 * invalid input or if the speaker has not started. Does not interrupt playback. */
bool app_media_set_volume(unsigned level);

/* Borrow immutable data until reboot. Playback is asynchronous. */
bool app_media_play(const uint8_t *data, size_t length, bool video, unsigned token);
/* Worker-only callbacks. Read returns 1..bytes, 0 at EOF or a negative error.
 * Each successful open has exactly one close, including cancellation. */
bool app_media_stream(unsigned clip, unsigned token, bool (*open)(unsigned clip),
                      int (*read)(void *dst, size_t bytes), void (*close)(void));
/* Same packet format and ownership, but only play the embedded PCM. The
 * placeholder JPEG stays compressed for songs and recorded messages. */
bool app_media_stream_audio(unsigned clip, unsigned token, bool (*open)(unsigned clip),
                            int (*read)(void *dst, size_t bytes), void (*close)(void));
/* Duration of bundled mono PCM, rounded down like app_media_position_ms. */
unsigned app_media_pcm_ms(size_t length);
/* Music resume points round down to 25 ms. The mapped PCM request fails
 * for an offset at or beyond EOF. The worker opens a stream at start_ms or
 * earlier. On success, open reports the actual packet boundary in skipped_ms
 * (zero when reading from the beginning). The worker skips the difference. */
bool app_media_play_music(const uint8_t *data, size_t length, unsigned token, unsigned start_ms);
bool app_media_stream_music(unsigned clip, unsigned token, unsigned start_ms,
                            bool (*open)(unsigned clip, unsigned start_ms, unsigned *skipped_ms),
                            int (*read)(void *dst, size_t bytes), void (*close)(void));
/* Same lifetime and callbacks as app_media_stream, for raw mono 16 kHz s16le.
 * Each positive read must return an even byte count. */
bool app_media_speak(unsigned clip, unsigned token, bool (*open)(unsigned clip),
                     int (*read)(void *dst, size_t bytes), void (*close)(void));
/* Nonblocking. Position of this selection in submitted audio, excluding
 * drain silence. Pauses hold the cursor. Stop or replay resets it immediately.
 * Music includes its starting offset and retains progress after an error. */
uint32_t app_media_position_ms(unsigned token);
void app_media_pause(bool paused);
void app_media_stop(void);

/* Feed only live recording samples from the mic task. Finish commits the message. */
void app_media_record(unsigned token);
void app_media_pcm(const int16_t *samples, size_t count);
void app_media_finish(void);
/* Remove the last second of input. Emit EMPTY unless sufficient speech remains. */
void app_media_finish_on_wake(void);

/* Background only. After each volume check, grant space not available to the
 * media cache. Mount after verifying existing /nand, never format here. */
void app_media_message_set_budget(size_t bytes);
void app_media_message_mount(void);
/* True when the NOR prefix has a reliable index. A later NAND mount can
 * only extend this sequence. Export oldest first as signed 16 kHz mono PCM.
 * Capacity and return value are in samples (up to 320000). Zero on failure. */
bool app_media_messages_ready(void);
size_t app_media_message_export(unsigned ordinal, int16_t *dst, size_t capacity);
/* Background only. Stable physical ID for receipts. Zero if unavailable. */
uint32_t app_media_message_identity(unsigned ordinal);
/* UI-safe. Oldest-first. False while the worker loads missing metadata.
 * Retry on a subsequent frame. Each bin is an absolute peak from 0 to 255. */
bool app_media_message_info(unsigned ordinal, unsigned *duration_ms, uint8_t peaks[48]);
/* Play by oldest-first ordinal without reinterpreting a stale gallery count. */
bool app_media_message_play_ordinal(unsigned ordinal, unsigned token);

/* Playback is newest first. The ordinal is fixed when posting the command. */
int app_media_message_count(void);
bool app_media_message(int index, unsigned token);

#ifdef __cplusplus
}
#endif
