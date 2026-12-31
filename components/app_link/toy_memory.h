// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdbool.h>
#include <stddef.h>

/* Called serially from the recognition worker after nvs_flash_init().
 * First handle local turns, then block private text before any dialogue call.
 * Use a reply buffer of at least 128 bytes. No text is logged. */
bool toy_memory_turn(const char *spoken, char *reply, size_t size);
bool toy_memory_is_private(const char *spoken);
/* An optional preference hint only. Never includes a nickname or raw speech. */
void toy_memory_context(const char *spoken, char *out, size_t size);

/* Forget the referent of "this", without changing saved preferences. Worker only. */
void toy_memory_end_turns(void);
