// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Initialize once before publishing a nonzero message count. All publishers
// hold the message storage mutex. The UI never acquires that mutex.
void message_cards_init(void (*wake_worker)(void));
bool message_cards_next(unsigned *ordinal);
void message_cards_retry(unsigned ordinal);
void message_cards_publish(unsigned ordinal, const uint8_t *codes, size_t count);
