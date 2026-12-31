// SPDX-License-Identifier: Apache-2.0
#include "learning_link.h"
#include "app_link.h"
#include "link_internal.h"
#include "media_store.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_random.h"
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

enum {
    MAX_DECK = 512 * 1024, TERM_BYTES = 16, CARD_HEADER = 24, MAX_SOUND = 32000,
    MIN_SOUND = 800, MAX_PATH = 16384, MAX_STROKES = 48, REVIEW_SECONDS = 30 * 60,
    MAX_CARDS = 12, OWNER_BYTES = 32, EARLIEST_TIME = 1704067200,
    STAGING = 32, MAX_PENDING = 512, MAX_REJECTED = 16, RETRY_TICKS = 15, DECK_RETRY = 60,
    PSRAM = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT, PSRAM_RESERVE = 4 * 1024 * 1024,
};

typedef struct {
    uint8_t id[16];
    char term[TERM_BYTES];
    uint32_t at;
    uint8_t helped, preview;
    uint16_t rejection; // Previously zero-filled padding in the original snapshot.
} result_t;

typedef struct {
    uint8_t owner[OWNER_BYTES];
    uint32_t count;
    result_t answers[MAX_PENDING + MAX_REJECTED];
} outbox_t;

_Static_assert(sizeof(result_t) == 40, "preserve queued answer layout");
_Static_assert(sizeof(outbox_t) <= 65536, "result snapshot limit");

// Single-producer (render) / single-consumer (sync) staging works before
// storage is mounted. Do not allocate, wait on a mutex, or write flash here.
static struct {
    atomic_uint read, write;
    result_t slots[STAGING];
} incoming;

// The sync task owns all I/O, including retries and the two NAND snapshots.
// Only the deck pointer, byte count and revision are also read by the UI.
// Gate protects their publication, never any I/O or allocation.
static atomic_flag gate = ATOMIC_FLAG_INIT;
static struct {
    outbox_t *outbox;
    uint8_t *deck;
    size_t bytes;
    unsigned revision, rejected;
    unsigned day, retry, deck_retry, outbox_wait, deck_wait;
    uint32_t refreshed;
    bool restored, dirty, need_deck, deck_dirty;
} syncer;

static bool valid_term(const char *term)
{
    if (!term) return false;
    const uint8_t *s = (const uint8_t *)term;
    // Only CJK Unified Ideographs (matching Studio). Reject JSON punctuation,
    // incomplete UTF-8 and noncanonical encodings before any serialization.
    for (unsigned i = 0; i < 4; i++, s += 3) {
        if (!s[0]) return i > 0;
        if (s[0] < 0xe4 || s[0] > 0xe9 || (s[1] & 0xc0) != 0x80 || (s[2] & 0xc0) != 0x80)
            return false;
        unsigned cp = ((s[0] & 15) << 12) | ((s[1] & 63) << 6) | (s[2] & 63);
        if (cp < 0x4e00) return false;
    }
    return !*s;
}

static uint32_t current_time(void)
{
    time_t now = time(NULL);
    return now >= EARLIEST_TIME && now <= UINT32_MAX ? (uint32_t)now : 0;
}

bool learning_result(const char *term, bool helped, bool preview)
{
    if (!valid_term(term)) return false;
    unsigned write = atomic_load(&incoming.write);
    if (write - atomic_load(&incoming.read) >= STAGING) return false;
    result_t result = {.at = current_time(), .helped = helped, .preview = preview};
    esp_fill_random(result.id, sizeof result.id);
    memcpy(result.term, term, strlen(term) + 1);
    incoming.slots[write % STAGING] = result;
    atomic_store(&incoming.write, write + 1);
    return true;
}

size_t learning_deck(void *dst, size_t capacity, unsigned *revision)
{
    if (!dst || !revision || atomic_flag_test_and_set(&gate)) return 0;
    size_t bytes = syncer.bytes;
    if (bytes && bytes <= capacity) {
        memcpy(dst, syncer.deck + OWNER_BYTES, bytes);
        *revision = syncer.revision;
    } else bytes = 0;
    atomic_flag_clear(&gate);
    return bytes;
}

static uint32_t u32le(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static bool valid_strokes(const uint8_t *p, size_t n, size_t chars)
{
    for (size_t c = 0; c < chars; c++) {
        if (!n || !*p || *p > MAX_STROKES) return false;
        unsigned strokes = *p++;
        n--;
        while (strokes--) {
            if (!n || !*p) return false;
            size_t size = 1 + (size_t)*p * 2;
            if (size > n) return false;
            p += size;
            n -= size;
        }
    }
    return !n;
}

static bool valid_deck(const uint8_t *p, size_t n)
{
    if (n < 8 || n > MAX_DECK || memcmp(p, "HZ01", 4)) return false;
    unsigned count = u32le(p + 4);
    if (count < 3 || count > MAX_CARDS) return false;
    p += 8;
    n -= 8;
    const char *seen[MAX_CARDS];
    for (unsigned i = 0; i < count; i++) {
        const char *term = (const char *)p;
        // The final byte of this 16-byte field marks review (skip the intro).
        if (n < CARD_HEADER || !valid_term(term) || p[TERM_BYTES-1] > 1) return false;
        for (unsigned j = 0; j < i; j++) if (!strcmp(seen[j], term)) return false;
        seen[i] = term;
        size_t stroke = u32le(p + TERM_BYTES), sound = u32le(p + TERM_BYTES + 4);
        n -= CARD_HEADER;
        p += CARD_HEADER;
        if (sound < MIN_SOUND || sound > MAX_SOUND || stroke > MAX_PATH || sound + stroke > n ||
            !valid_strokes(p, stroke, strlen(term) / 3)) return false;
        n -= sound + stroke;
        p += sound + stroke;
    }
    return !n;
}

// Preserve a bounded prefix of terminal rejections. Keep those entries
// separate from the retry FIFO even after reboot, with the same record ABI.
static bool valid_outbox(const outbox_t *box, size_t size, const uint8_t *owner, unsigned *rejected)
{
    if (size < offsetof(outbox_t, answers) || memcmp(owner, box->owner, OWNER_BYTES) ||
        box->count > MAX_PENDING + MAX_REJECTED ||
        size != offsetof(outbox_t, answers) + box->count * sizeof(result_t)) return false;
    unsigned prefix = 0;
    for (size_t i = 0; i < box->count; i++) {
        const result_t *item = &box->answers[i];
        if (!valid_term(item->term) || item->helped > 1 || item->preview > 1 ||
            (item->at && item->at < EARLIEST_TIME)) return false;
        if (!item->rejection) continue;
        if (item->rejection != LEARN_INVALID && item->rejection != LEARN_CONFLICT) return false;
        if (i != prefix || prefix >= MAX_REJECTED) return false;
        ++prefix;
    }
    if (box->count - prefix > MAX_PENDING) return false;
    *rejected = prefix;
    return true;
}

static bool restore_outbox(bool disk)
{
    uint8_t owner[OWNER_BYTES];
    if (!recording_owner_digest(owner)) return false;
    outbox_t *box = heap_caps_malloc(sizeof *box, PSRAM);
    if (!box) return false;
    int n = disk ? media_store_learning_load(false, box, sizeof *box) : -1;
    if (n == -2) { // Never replace unread answers after a transient I/O failure.
        heap_caps_free(box);
        return false;
    }
    if (n < 0 || !valid_outbox(box, (size_t)n, owner, &syncer.rejected)) {
        memcpy(box->owner, owner, OWNER_BYTES);
        box->count = 0;
    }
    syncer.outbox = box;
    syncer.need_deck = true;
    return true;
}

static void drain_incoming(outbox_t *box)
{
    unsigned read = atomic_load(&incoming.read);
    unsigned end = atomic_load(&incoming.write);
    while (read != end && box->count - syncer.rejected < MAX_PENDING) {
        box->answers[box->count++] = incoming.slots[read++ % STAGING];
        syncer.dirty = true;
    }
    atomic_store(&incoming.read, read);
}

static void checkpoint(outbox_t *box, bool disk)
{
    if (!disk || !syncer.dirty || syncer.outbox_wait || link_playing()) return;
    size_t bytes = offsetof(outbox_t, answers) + box->count * sizeof(result_t);
    if (media_store_learning_save(false, box, bytes)) syncer.dirty = false;
    else {
        syncer.outbox_wait = RETRY_TICKS;
        ESP_LOGW("xiaote_learn", "Answer checkpoint deferred");
    }
}

static int deliver(const result_t *item)
{
    static const char alphabet[] = "0123456789abcdef";
    char id[33], body[128];
    for (size_t i = 0; i < sizeof item->id; i++) {
        id[2*i] = alphabet[item->id[i] >> 4];
        id[2*i+1] = alphabet[item->id[i] & 15];
    }
    id[32] = 0;
    int n = snprintf(body, sizeof body, "{\"id\":\"%s\",\"term\":\"%s\",\"helped\":%s,"
                     "\"preview\":%s,\"at\":%u}", id, item->term, item->helped ? "true" : "false",
                     item->preview ? "true" : "false", (unsigned)item->at);
    if (n <= 0 || (size_t)n >= sizeof body) return LEARN_RETRY;
    return link_upload_learning(body, (size_t)n);
}

// Takes ownership on every path. Shrink the staging area before publication.
static bool publish(uint8_t *candidate, size_t bytes, bool downloaded)
{
    if (bytes == syncer.bytes && !memcmp(candidate, syncer.deck, OWNER_BYTES + bytes)) {
        heap_caps_free(candidate);
        return true;
    }
    uint8_t *trimmed = heap_caps_realloc(candidate, OWNER_BYTES + bytes, PSRAM);
    if (trimmed) candidate = trimmed;
    if (atomic_flag_test_and_set(&gate)) {
        heap_caps_free(candidate);
        return false;
    }
    uint8_t *old = syncer.deck;
    syncer.deck = candidate;
    syncer.bytes = bytes;
    ++syncer.revision;
    atomic_flag_clear(&gate);
    syncer.deck_dirty = downloaded;
    heap_caps_free(old);
    if (downloaded) ESP_LOGI("xiaote_learn", "New lesson loaded from Studio");
    else ESP_LOGI("xiaote_learn", "Lesson restored from cache");
    return true;
}

static bool load_deck(bool disk)
{
    if (heap_caps_get_free_size(PSRAM) < PSRAM_RESERVE + OWNER_BYTES + MAX_DECK) return false;
    uint8_t *candidate = heap_caps_malloc(OWNER_BYTES + MAX_DECK, PSRAM);
    if (!candidate) return false;
    const uint8_t *owner = syncer.outbox->owner;
    if (disk) {
        int n = media_store_learning_load(true, candidate, OWNER_BYTES + MAX_DECK);
        if (n > OWNER_BYTES && !memcmp(candidate, owner, OWNER_BYTES) &&
            valid_deck(candidate + OWNER_BYTES, (size_t)n - OWNER_BYTES)) {
            return publish(candidate, (size_t)n - OWNER_BYTES, false);
        }
        heap_caps_free(candidate);
        return n != -2;
    }
    memcpy(candidate, owner, OWNER_BYTES);
    int n = link_download("/learn/deck", candidate + OWNER_BYTES, MAX_DECK);
    if (n > 0 && valid_deck(candidate + OWNER_BYTES, (size_t)n))
        return publish(candidate, (size_t)n, true);
    heap_caps_free(candidate);
    return false;
}

static void update_deck(bool disk)
{
    if (syncer.deck_retry) --syncer.deck_retry;
    uint32_t now = current_time();
    unsigned day = (unsigned)(((uint64_t)now + 8 * 3600) / 86400);
    // A retryable upload failure need not imply that the deck is unavailable.
    if (!syncer.deck_retry && app_link_online() && !link_playing() &&
        (syncer.need_deck || syncer.day != day || now - syncer.refreshed >= REVIEW_SECONDS)) {
        if (load_deck(false)) {
            syncer.restored = true;
            syncer.need_deck = false;
            syncer.day = day;
            syncer.refreshed = now;
        } else syncer.deck_retry = DECK_RETRY;
    }
    if (!disk || !syncer.deck_dirty || syncer.deck_wait || link_playing()) return;
    if (media_store_learning_save(true, syncer.deck, OWNER_BYTES + syncer.bytes)) {
        syncer.deck_dirty = false;
        ESP_LOGI("xiaote_learn", "Lesson cache saved");
    } else {
        syncer.deck_wait = RETRY_TICKS;
        ESP_LOGW("xiaote_learn", "Lesson checkpoint deferred");
    }
}

static void remove_at(outbox_t *box, unsigned index)
{
    --box->count;
    memmove(box->answers + index, box->answers + index + 1, (box->count - index) * sizeof(result_t));
}

static void send_next(outbox_t *box, bool disk)
{
    result_t *item = &box->answers[syncer.rejected];
    int status = deliver(item);
    if (status == LEARN_SAVED) {
        remove_at(box, syncer.rejected);
    } else if (status == LEARN_INVALID || status == LEARN_CONFLICT) {
        // The server rejected only this record. Retain it locally for diagnosis
        // without exposing any identifier or study content in logs.
        ESP_LOGW("xiaote_learn", "Answer quarantined (HTTP %d)", status);
        item->rejection = (uint16_t)status;
        if (syncer.rejected == MAX_REJECTED) remove_at(box, 0);
        else ++syncer.rejected;
    } else {
        syncer.retry = RETRY_TICKS;
        return;
    }
    syncer.dirty = true;
    syncer.need_deck = true;
    checkpoint(box, disk); // A lost checkpoint may replay the same ID.
}

bool learning_shutdown_ready(bool disk)
{
    if (atomic_load(&incoming.read) != atomic_load(&incoming.write)) return false;
    if (disk) return !syncer.dirty;
    // With no checkpoint, dirty stays set even after Studio accepted the last answer.
    return !syncer.outbox || syncer.outbox->count <= syncer.rejected;
}

void learning_sync_step(bool disk)
{
    if (link_playing() || (!syncer.outbox && !restore_outbox(disk))) return;
    outbox_t *box = syncer.outbox;
    if (syncer.outbox_wait) --syncer.outbox_wait;
    if (syncer.deck_wait) --syncer.deck_wait;
    drain_incoming(box);
    checkpoint(box, disk);
    // Keep the offline deck usable while previously queued results drain.
    if (!syncer.restored && !link_playing()) syncer.restored = !disk || load_deck(true);
    if (syncer.retry) --syncer.retry;
    if (box->count > syncer.rejected && !syncer.retry && app_link_online() && !link_playing()) {
        send_next(box, disk);
        return; // At most one network action per idle poll.
    }
    update_deck(disk);
}
