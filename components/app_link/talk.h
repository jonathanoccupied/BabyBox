// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdbool.h>
#include <stdint.h>

// Only the speech worker calls this API. No file IDs and no API keys here.
typedef struct {
    int action;  // zero means speak the answer
    char query[193], answer[257];
} talk_result_t;
char *talk_request(const char *spoken, const char *preferences, int64_t now_seconds);
bool talk_parse(const char *spoken, const char *json, talk_result_t *out);
// Match only an unambiguous, complete playback command after ASR.
int talk_transport(const char *spoken);
bool talk_wants_recording(const char *s);
bool talk_end(const char *spoken);
void talk_remember(const char *spoken, const char *reply, int64_t now_seconds);
void talk_reset(void);
