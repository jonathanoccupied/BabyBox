#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    LOG_BYTES = 0x200000,
    PAGE_BYTES = 4096,
    MAX_PAGES = LOG_BYTES / PAGE_BYTES,
};

typedef struct {
    bool (*read)(size_t offset, void *out, size_t length);
    bool (*erase)(size_t offset, size_t length);
    bool (*write)(size_t offset, const void *data, size_t length);
} message_io_t;

typedef struct {
    message_io_t io;
    uint16_t pages[MAX_PAGES];
    unsigned count;
    unsigned next_page;
    uint8_t scratch[1024];
} message_log_t;

bool message_scan(message_log_t *log, message_io_t io);
size_t message_load(const message_log_t *log, int index, uint8_t *dst);
bool message_append(message_log_t *log, const uint8_t *data, size_t length);

// Shared DDM1 header. Both stores commit the same mu-law payload.
typedef struct {
    uint32_t magic, size, inverted_size, checksum;
} message_header_t;
message_header_t message_header(const uint8_t *data, size_t length);
bool message_header_valid(const message_header_t *header);
bool message_has_room(const message_log_t *log);
size_t message_read(const message_log_t *log, unsigned ordinal, uint8_t *dst,
                    size_t capacity, const uint8_t *mapping);
