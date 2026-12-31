// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    APP_SPEECH_PASSIVE = 0,
    APP_SPEECH_COMMAND,
    APP_SPEECH_MUTED,
    APP_SPEECH_RECORDING,
};

enum {
    APP_SPEECH_WAKE = 1,
    APP_SPEECH_VIDEO,
    APP_SPEECH_MUSIC,
    APP_SPEECH_LISTEN,
    APP_SPEECH_RECORD,
    APP_SPEECH_PAUSE,
    APP_SPEECH_RESUME,
    APP_SPEECH_NEXT,
    APP_SPEECH_PREV,
    APP_SPEECH_HOME,
    APP_SPEECH_REPEAT,
    APP_SPEECH_TIMEOUT,
    APP_SPEECH_MISSING = 20,
    APP_SPEECH_CLARIFY = 21,
    APP_SPEECH_BROWSE = 22,
    APP_SPEECH_PHOTO = 23,
    APP_SPEECH_BROWSE_MUSIC = 24,
    APP_SPEECH_BROWSE_MESSAGES = 25,
    APP_SPEECH_BROWSE_PHOTOS = 26,
    APP_SPEECH_VOLUME = 27,
    APP_SPEECH_UNHEARD = 28,
    APP_SPEECH_SERVICE_ERROR = 29,
};

/** Register optional command-only ASR before start. A null hook disables it. */
void app_speech_set_cloud(bool (*connected)(void),
                          int (*recognize)(const int16_t *samples, size_t count, unsigned *clip));

/** Register before start. The mic task lends a cumulative 16 kHz mono PCM
 * prefix for online commands only. Copy or drop it immediately, never block.
 * Completion or cancellation delivers (NULL, 0, route, true) once per online
 * capture, including short or silent turns. Reject stale route IDs downstream. */
void app_speech_set_partial(void (*partial)(const int16_t *pcm, size_t count,
                                            unsigned route, bool final));

/** Feed each outgoing 16 kHz mono PCM block before writing it to the speaker.
 * Copies samples locally for wake-word echo reduction. Never blocks playback. */
void app_speech_playback(const int16_t *samples, size_t count);

/** Current speaker envelope (0..100). Decays to zero after playback stops. */
unsigned app_speech_voice_level(void);

/** True after submission until the microphone publishes a result or changes route. */
bool app_speech_thinking(void);

/** Query the renderer's current route, including the interval while its
 * result is queued. Pass the last route returned by app_speech_set_mode. */
bool app_speech_route_thinking(unsigned route);

/** Stable route of the recognition worker's current callback, or zero when idle.
 * A newer microphone route may already have been selected. */
unsigned app_speech_recognition_route(void);

/** Recognition worker only, inside recognize(). Announce a playable
 * synthesized clip before completing its transfer. Rejected after rerouting.
 * The microphone publishes at most one event for this command. */
bool app_speech_reply_ready(unsigned clip);

/** Recognition worker only. False on interruption. A published, playing
 * answer still owns its download while the microphone listens for wake. */
bool app_speech_turn_active(void);

/** Start the sole microphone reader after speaker init. Callbacks run on its task. */
esp_err_t app_speech_start(void (*on_event)(int command, unsigned route, unsigned clip),
                           void (*on_pcm)(const int16_t *samples, size_t count));

/** Gate local wake detection independently of the microphone route. Enabled
 * by default. Set before switching pages. Leaves commands, recording, playback
 * levels, and an existing online reply untouched. */
void app_speech_allow_wake(bool enabled);

/** Start a new capture route. Drop stale wake and command results. */
unsigned app_speech_set_mode(int mode);

#ifdef __cplusplus
}
#endif
