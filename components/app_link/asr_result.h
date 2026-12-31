// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stddef.h>
#include <string.h>

// Only a valid provider response can confirm silence. A failed transport or
// malformed response leaves the result unknown and cannot authorize a command.
typedef enum { ASR_FAILED, ASR_EMPTY, ASR_TEXT } asr_result_t;

static inline asr_result_t asr_copy_text(const char *text, char *dst, size_t capacity)
{
    if (!text || strlen(text) >= capacity) return ASR_FAILED;
    if (!text[strspn(text, " \r\n\t")]) return ASR_EMPTY;
    strcpy(dst, text);
    return ASR_TEXT;
}
