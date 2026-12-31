// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

enum { ENTRY_LIMIT=256, TEXT_LIMIT=400, ASSET_LEN=32, MISSING=20, AMBIGUOUS=21 };

typedef struct {
    unsigned id;
    uint32_t size; // bytes of cacheable data, zero for packages larger than UINT32_MAX
    uint8_t kind;
    char asset[ASSET_LEN + 1];
    char name[TEXT_LIMIT + 1];
    char tags[TEXT_LIMIT + 1];
    char title[145]; // Original spelling retained independently from search keys.
    bool stored, wanted;
    uint32_t played; // Monotonic recency, zero for an untouched catalog entry.
    bool pending; // Need a versioned download when RAM staging was unavailable.
    uint8_t *data;
} entry_t;

typedef struct {
    size_t count, selected; // 1-based selected position, or zero before first selection
    int kind;
    uint16_t slots[ENTRY_LIMIT]; // 1-based directory slots. Zero is a withdrawn entry.
    char query[TEXT_LIMIT + 1];
} choices_t;

typedef struct {
    size_t count;
    entry_t entries[ENTRY_LIMIT];
    choices_t choices; // in PSRAM; protected by cache.lock
} directory_t;

static inline bool playable(const entry_t *e, int kind, bool live)
{
    return e->kind == kind && (live || e->stored || e->data);
}

// Caller owns or locks the directory throughout each operation.
void catalog_normalize(char *dst, const char *src);
char *catalog_term(char *query);
int catalog_selection(const char *p);
int catalog_choose(directory_t *dir, int pick, unsigned *clip, bool live);
int catalog_resolve(directory_t *dir, int kind, char *q, unsigned *clip, bool live);
entry_t *catalog_find(directory_t *dir, unsigned id);
bool catalog_parse(directory_t *dir, const char *json);
