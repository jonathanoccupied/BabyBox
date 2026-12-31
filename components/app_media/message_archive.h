// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { MESSAGE_LIMIT = 1024 };

// Single writer. The caller holds the message store mutex across every
// published operation. A private scan does not require that mutex.
typedef struct {
    uint32_t ids[MESSAGE_LIMIT];
    uint32_t next;
    unsigned count;
    uint8_t scratch[1024];
} message_archive_t;

bool message_archive_scan(message_archive_t *archive);
bool message_archive_has_room(const message_archive_t *archive);
bool message_archive_append(message_archive_t *archive, const uint8_t *data, size_t length);
size_t message_archive_read_idle(const message_archive_t *archive, unsigned ordinal,
                                 uint8_t *dst, size_t capacity, bool (*busy)(void));
size_t message_archive_read(const message_archive_t *archive, unsigned ordinal,
                            uint8_t *dst, size_t capacity);
