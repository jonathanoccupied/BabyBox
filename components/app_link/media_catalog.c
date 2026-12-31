// SPDX-License-Identifier: Apache-2.0
#include "media_catalog.h"
#include "app_link.h"
#include "cJSON.h"
#include <string.h>
#include <stdio.h>

enum { REPLY_MIN=0x60000000, ITEM_BYTES=4096 };

void catalog_normalize(char *dst, const char *src)
{
    for (; *src; ++src) {
        unsigned char byte = (unsigned char)*src;
        if (byte < 128 && strchr(" \t\n\r-,._/|!?;:\"'", byte)) continue;
        if (byte >= 0xe2 && src[1] && src[2]) {
            const char mark[4] = {src[0], src[1], src[2], 0};
            if (strstr("。，？！、：；“”‘’《》…　", mark)) {
                src += 2;
                continue;
            }
        }
        *dst++ = byte >= 'A' && byte <= 'Z' ? byte + ('a' - 'A') : byte;
    }
    *dst = 0;
}

char *catalog_term(char *query)
{
    static const char *const starts[] = {
        "我想看", "我想听", "我要看", "我要听", "给我放", "请播放", "播放", "放一下", "看", "听",
    };
    for (size_t i = 0; i < sizeof starts / sizeof *starts; ++i) {
        size_t len = strlen(starts[i]);
        if (!strncmp(query, starts[i], len) && query[len]) return query + len;
    }
    return query;
}

static int score(const entry_t *e, const char *q)
{
    if (!*q) return (e->data || e->stored) ? 2 : 1;
    if (!strcmp(e->name, q)) return 4;
    if (!strcmp(e->tags, q)) return 3;
    if (strstr(e->name, q)) return 2;
    return strstr(e->tags, q) ? 1 : 0;
}

enum { LAST = -1, NEXT = -2, OUT_OF_RANGE = ENTRY_LIMIT + 1 };

static bool consume(const char **text, const char *prefix)
{
    size_t n = strlen(prefix);
    if (strncmp(*text, prefix, n)) return false;
    *text += n;
    return true;
}

static int digit(const char **text)
{
    static const char *const digits[] = {"零","一","二","三","四","五","六","七","八","九"};
    for (int i = 0; i < 10; ++i) if (consume(text, digits[i])) return i;
    return consume(text, "两") ? 2 : -1;
}

static int ordinal(const char **text)
{
    if (**text >= '0' && **text <= '9') {
        int n = 0;
        while (**text >= '0' && **text <= '9') {
            if (n <= ENTRY_LIMIT) n = n * 10 + (**text - '0');
            ++*text;
        }
        return n > 0 && n <= ENTRY_LIMIT ? n : OUT_OF_RANGE;
    }
    int d = digit(text);
    int n = 0;
    if (d > 0 && consume(text, "百")) {
        n = d * 100;
        consume(text, "零");
        d = digit(text);
    }
    if (consume(text, "十")) {
        n += (d < 0 ? 1 : d) * 10;
        d = digit(text);
    }
    if (!n && d < 0) return 0;
    if (d > 0) n += d;
    return n ? n : OUT_OF_RANGE;
}

int catalog_selection(const char *p)
{
    consume(&p, "就");
    if (!consume(&p, "我要") && !consume(&p, "我选")) consume(&p, "选");
    int pick;
    if (consume(&p, "最后一个")) pick = LAST;
    else if (consume(&p, "随便一个")) pick = 1;
    else if (consume(&p, "换一个") || consume(&p, "下一个")) pick = NEXT;
    else {
        consume(&p, "第");
        pick = ordinal(&p);
        consume(&p, "个");
    }
    return !*p || !strcmp(p, "吧") || !strcmp(p, "呀") ? pick : 0;
}

int catalog_choose(directory_t *dir, int pick, unsigned *clip, bool live)
{
    choices_t *c = &dir->choices;
    if (!c->count) return MISSING;
    if (pick == LAST) pick = (int)c->count;
    if (pick == NEXT) pick = (int)(c->selected % c->count) + 1;
    if (pick < 1 || (size_t)pick > c->count || !c->slots[pick - 1]) return MISSING;
    // Preserve previously spoken numbers even when a source becomes unavailable.
    const entry_t *e = &dir->entries[c->slots[pick - 1] - 1];
    if (!playable(e, c->kind, live)) return MISSING;
    c->selected = (size_t)pick;
    *clip = e->id;
    return c->kind;
}

// Model queries can include both the title and a qualifier. Never split
// ordinary numeric titles such as "小火车2" or an exact title ending in "第一".
static int qualifier(char *q)
{
    for (char *s = q + 1; *s; ++s) {
        if (strncmp(s, "第", 3) && strncmp(s, "最后", 6) &&
            strncmp(s, "随便", 6) && strncmp(s, "换一个", 9)) continue;
        int pick = catalog_selection(s);
        if (pick) {
            *s = 0;
            return pick;
        }
    }
    return 0;
}

int catalog_resolve(directory_t *dir, int kind, char *q, unsigned *clip, bool live)
{
    choices_t *c = &dir->choices;
    int pick = catalog_selection(q);
    if (pick && c->count && c->kind == kind) return catalog_choose(dir, pick, clip, live);
    bool literal = false;
    for (size_t i = 0; i < dir->count && !literal; ++i) {
        const entry_t *e = &dir->entries[i];
        literal = playable(e, kind, live) && !strcmp(q, e->name);
    }
    if (pick && !literal) {
        c->count = 0;
        return MISSING;
    }
    pick = *q && !literal ? qualifier(q) : 0;
    if (pick && c->count && c->kind == kind && !strcmp(q, c->query)) {
        return catalog_choose(dir, pick, clip, live);
    }
    c->kind = kind;
    c->count = c->selected = 0;
    memcpy(c->query, q, strlen(q) + 1);
    int best = 0;
    const char *first = NULL;
    bool different = false;
    for (size_t i = 0; i < dir->count; i++) {
        const entry_t *e = &dir->entries[i];
        if (!playable(e, kind, live)) continue;
        int rank = score(e, q);
        if (!rank || rank < best || (!*q && rank == best)) continue;
        if (rank > best) {
            best = rank;
            c->count = 0;
            first = e->name;
            different = false;
        }
        c->slots[c->count++] = (uint16_t)(i + 1);
        if (strcmp(first, e->name)) different = true;
    }
    if (!pick && different) return AMBIGUOUS;
    int result = catalog_choose(dir, pick ? pick : 1, clip, live);
    if (c->count == 1) c->count = 0;
    return result;
}

entry_t *catalog_find(directory_t *dir, unsigned id)
{
    for (size_t i = 0; dir && i < dir->count; i++) {
        if (dir->entries[i].id == id) return &dir->entries[i];
    }
    return NULL;
}

static bool number(const cJSON *obj, const char *key, uint64_t max, uint64_t *value)
{
    const cJSON *n = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (!cJSON_IsNumber(n) || !(n->valuedouble >= 1 && n->valuedouble <= max)) return false;
    *value = (uint64_t)n->valuedouble;
    return (double)*value == n->valuedouble;
}

static bool item(directory_t *dir, const cJSON *obj)
{
    if (!cJSON_IsObject(obj) || cJSON_GetArraySize(obj) != 6) return false;
    const char *name = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(obj, "name"));
    const char *tags = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(obj, "tags"));
    const char *asset = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(obj, "asset"));
    uint64_t id, kind, bytes;
    if (!name || !tags || strlen(name) > TEXT_LIMIT || strlen(tags) > TEXT_LIMIT ||
        !asset || strlen(asset) != ASSET_LEN || strspn(asset, "0123456789abcdef") != ASSET_LEN ||
        !number(obj, "id", REPLY_MIN - 1, &id) || catalog_find(dir, (unsigned)id) ||
        !number(obj, "kind", APP_IMAGE, &kind) || kind < APP_VIDEO ||
        (kind>APP_VOICE && kind!=APP_IMAGE) ||
        !number(obj, "bytes", 9007199254740991ULL, &bytes)) return false;
    entry_t *e = &dir->entries[dir->count++];
    e->id = (unsigned)id;
    e->kind = (int)kind;
    e->size = bytes <= UINT32_MAX ? (uint32_t)bytes : 0; // large clips remain searchable
    memcpy(e->asset, asset, sizeof e->asset);
    size_t limit=strlen(name);
    if (limit>=sizeof e->title) {
        limit=sizeof e->title-1;
        while (limit && (name[limit]&0xc0)==0x80) --limit;
    }
    memcpy(e->title,name,limit);
    e->title[limit]=0;
    catalog_normalize(e->name, name);
    // The parent may use a punctuation-only filename. Never let one such
    // item block the entire catalog, particularly withdrawals.
    if (!e->name[0] && *name) snprintf(e->name,sizeof e->name,"media%u",e->id);
    catalog_normalize(e->tags, tags);
    e->data = NULL;
    e->played = 0;
    e->stored = e->wanted = e->pending = false;
    return *e->name != 0;
}

// Limit both nesting and temporary memory before cJSON sees untrusted input.
// One flat item at a time avoids thousands of small internal-RAM allocations.
static const char *object_end(const char *start)
{
    if (*start != '{') return NULL;
    bool quoted = false;
    for (const char *p = start + 1; *p && p - start < ITEM_BYTES; ++p) {
        if (*p == '"') quoted = !quoted;
        else if (quoted && *p == '\\') {
            ++p;
            if (!*p || !strncmp(p, "u0000", 5)) return NULL;
        } else if (!quoted && *p == '}') return p + 1;
        else if (!quoted && (*p == '{' || *p == '[')) return NULL;
    }
    return NULL;
}

static const char *space(const char *p) { return p + strspn(p, " \t\n\r"); }

bool catalog_parse(directory_t *dir, const char *json)
{
    dir->count = 0;
    const char *p = space(json);
    if (*p != '[') return false;
    p = space(p + 1);
    if (*p == ']') return !*space(p + 1);
    while (dir->count < ENTRY_LIMIT) {
        const char *end = object_end(p);
        if (!end) return false;
        const char *used = NULL;
        cJSON *obj = cJSON_ParseWithLengthOpts(p, (size_t)(end - p), &used, false);
        bool valid = used == end && item(dir, obj);
        cJSON_Delete(obj);
        if (!valid) return false;
        p = space(end);
        if (*p == ']') return !*space(p + 1);
        if (*p != ',') return false;
        p = space(p + 1);
    }
    return false;
}
