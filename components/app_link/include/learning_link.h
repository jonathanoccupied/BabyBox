// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// Render task only. Accept one completed answer into a bounded RAM queue.
// False means invalid text (1–4 Hanzi) or backpressure. No network or disk I/O.
// preview means the child saw the answer before this question.
bool learning_result(const char *term, bool helped, bool preview);

// Copy a complete HZ01 deck at a round boundary, at most 512 KiB. Returns
// zero when unavailable. Revision changes only with the published content.
size_t learning_deck(void *dst, size_t capacity, unsigned *revision);

#ifdef __cplusplus
}
#endif
