#include "message_store.h"
#include "media_core.h"
#include <string.h>

#define MESSAGE_V1 UINT32_C(0x314d4444)

_Static_assert(sizeof(message_header_t) == 16, "on-flash header must be 16 bytes");

#define CHECKSUM_SEED UINT32_C(2166136261)

typedef enum { VALID, CORRUPT, IO_FAILURE } check_t;

static uint32_t checksum(uint32_t sum, const uint8_t *data, size_t length)
{
    for (size_t i = 0; i < length; i++) sum = (sum ^ data[i]) * UINT32_C(16777619);
    return sum;
}

static check_t verify_payload(message_log_t *log, size_t offset, const message_header_t *header)
{
    size_t left = header->size;
    uint32_t sum = CHECKSUM_SEED;
    while (left) {
        const size_t n = left > sizeof log->scratch ? sizeof log->scratch : left;
        if (!log->io.read(offset, log->scratch, n)) return IO_FAILURE;
        sum = checksum(sum, log->scratch, n);
        left -= n;
        offset += n;
    }
    return sum == header->checksum ? VALID : CORRUPT;
}

static unsigned pages_for(size_t length)
{
    return (sizeof(message_header_t) + length + PAGE_BYTES - 1) / PAGE_BYTES;
}

bool message_header_valid(const message_header_t *header)
{
    return header->magic == MESSAGE_V1 && header->size > 0 && header->size <= MAX_SAMPLES &&
           header->inverted_size == ~header->size;
}

static bool valid_header(const message_header_t *header, unsigned page)
{
    return message_header_valid(header) && page + pages_for(header->size) <= MAX_PAGES;
}

message_header_t message_header(const uint8_t *data, size_t length)
{
    return (message_header_t){MESSAGE_V1, (uint32_t)length, ~(uint32_t)length,
                              checksum(CHECKSUM_SEED, data, length)};
}

bool message_has_room(const message_log_t *log)
{
    // Once NAND is needed the NOR prefix must remain permanently sealed,
    // including during a subsequent boot before NAND has been indexed.
    return log->next_page <= MAX_PAGES - pages_for(MAX_SAMPLES);
}

bool message_scan(message_log_t *log, message_io_t io)
{
    log->io = io;
    log->count = 0;
    log->next_page = 0;
    bool readable = true;
    for (unsigned page = 0; page < MAX_PAGES;) {
        message_header_t header;
        const size_t offset = page * PAGE_BYTES;
        if (!io.read(offset, &header, sizeof header)) {
            readable = false;
            page++;
            continue;
        }
        if (!valid_header(&header, page)) {
            page++;
            continue;
        }
        const check_t result = verify_payload(log, offset + sizeof header, &header);
        if (result == VALID) log->pages[log->count++] = page;
        if (result == IO_FAILURE) readable = false;
        page += pages_for(header.size);
        log->next_page = page;
    }
    // A read error can hide an occupied sector. Keep verified entries playable,
    // but never append to an uncertain tail until a clean scan succeeds.
    if (!readable) log->next_page = MAX_PAGES;
    return readable;
}

size_t message_read(const message_log_t *log, unsigned ordinal, uint8_t *dst,
                    size_t capacity, const uint8_t *mapping)
{
    if (ordinal >= log->count || !dst) return 0;
    const unsigned page = log->pages[ordinal];
    const size_t offset = page * PAGE_BYTES;
    message_header_t header;
    if (mapping) memcpy(&header, mapping + offset, sizeof header);
    else if (!log->io.read(offset, &header, sizeof header)) return 0;
    if (!valid_header(&header, page) || header.size > capacity) return 0;
    if (mapping) memcpy(dst, mapping + offset + sizeof header, header.size);
    else if (!log->io.read(offset + sizeof header, dst, header.size)) return 0;
    return checksum(CHECKSUM_SEED, dst, header.size) == header.checksum ? header.size : 0;
}

size_t message_load(const message_log_t *log, int index, uint8_t *dst)
{
    if ((unsigned)index >= log->count) return 0;
    return message_read(log, log->count - 1 - index, dst, MAX_SAMPLES, NULL);
}

bool message_append(message_log_t *log, const uint8_t *data, size_t length)
{
    if (!length || length > MAX_SAMPLES || log->next_page + pages_for(length) > MAX_PAGES) {
        return false;
    }
    const size_t offset = log->next_page * PAGE_BYTES;
    const message_header_t header = message_header(data, length);
    // Uncommitted tail pages remain reusable if power fails while writing payload.
    if (!log->io.erase(offset, pages_for(length) * PAGE_BYTES) ||
        !log->io.write(offset + sizeof header, data, length) ||
        verify_payload(log, offset + sizeof header, &header) != VALID) return false;

    message_header_t stored;
    if (!log->io.write(offset, &header, sizeof header) ||
        !log->io.read(offset, &stored, sizeof stored) ||
        memcmp(&stored, &header, sizeof stored) != 0) {
        // This sector belongs exclusively to the new entry, never an older one.
        if (!log->io.erase(offset, PAGE_BYTES)) log->next_page = MAX_PAGES;
        return false;
    }
    log->pages[log->count++] = log->next_page;
    log->next_page += pages_for(length);
    return true;
}
