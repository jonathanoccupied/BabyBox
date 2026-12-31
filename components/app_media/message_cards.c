// SPDX-License-Identifier: Apache-2.0
#include "message_cards.h"

#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include "app_media.h"
#include "esp_heap_caps.h"
#include "media_core.h"
#include "message_archive.h"

enum { BINS = 48, WORD_BITS = 32, WORDS = (MESSAGE_LIMIT + WORD_BITS - 1) / WORD_BITS };
typedef struct {
    unsigned duration;
    uint8_t peaks[BINS];
} card_t;

// Append-only ordinals make each published card immutable until reboot.
static card_t *cards;
static void (*signal_worker)(void);
static atomic_uint ready[WORDS], pending[WORDS], unavailable[WORDS];

void message_cards_init(void (*wake_worker)(void))
{
    cards = heap_caps_malloc(MESSAGE_LIMIT * sizeof *cards, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    signal_worker = wake_worker;
}

bool app_media_message_info(unsigned ordinal, unsigned *duration_ms, uint8_t peaks[BINS])
{
    if (!duration_ms || !peaks || ordinal >= MESSAGE_LIMIT ||
        ordinal >= (unsigned)app_media_message_count() || !cards) return false;
    const unsigned word = ordinal / WORD_BITS;
    const unsigned bit = 1u << (ordinal % WORD_BITS);
    if (!(atomic_load(&ready[word]) & bit)) {
        if (atomic_load(&unavailable[word]) & bit) return false;
        if (!(atomic_fetch_or(&pending[word], bit) & bit)) signal_worker();
        return false;
    }
    *duration_ms = cards[ordinal].duration;
    memcpy(peaks, cards[ordinal].peaks, BINS);
    return true;
}

bool message_cards_next(unsigned *ordinal)
{
    for (unsigned i = 0; i < WORDS; ++i) {
        unsigned bits = atomic_load(&pending[i]) & ~atomic_load(&ready[i]) & ~atomic_load(&unavailable[i]);
        if (bits) {
            *ordinal = i * WORD_BITS + (unsigned)__builtin_ctz(bits);
            return true;
        }
    }
    return false;
}

void message_cards_retry(unsigned ordinal)
{
    atomic_fetch_and(&pending[ordinal / WORD_BITS], ~(1u << (ordinal % WORD_BITS)));
}

void message_cards_publish(unsigned ordinal, const uint8_t *codes, size_t count)
{
    if (!cards || ordinal >= MESSAGE_LIMIT || count > MAX_SAMPLES) return;
    const unsigned word = ordinal / WORD_BITS;
    const unsigned bit = 1u << (ordinal % WORD_BITS);
    if (atomic_load(&ready[word]) & bit) return;
    card_t card = {0};
    if (!count) {
        // Do not hammer a damaged file on every frame. A later successful
        // explicit playback or backup can still publish a verified card.
        atomic_fetch_or(&unavailable[word], bit);
        message_cards_retry(ordinal);
        return;
    }
    card.duration = (unsigned)((count * 1000 + SAMPLE_RATE - 1) / SAMPLE_RATE);
    size_t offset = 0;
    for (unsigned i = 0; i < BINS; ++i) {
        const size_t end = (i + 1) * count / BINS;
        // G.711 mu-law stores the sign separately. Lower seven-bit codes
        // have larger magnitude. Decode just the peak of each interval.
        uint8_t smallest = 127;
        while (offset < end) {
            uint8_t code = codes[offset++] & 127;
            if (code < smallest) smallest = code;
        }
        unsigned peak = (unsigned)abs(decode_voice(smallest));
        card.peaks[i] = (uint8_t)((peak * 255 + 16062) / 32124);
    }
    cards[ordinal] = card;
    atomic_fetch_or(&ready[word], bit);
    message_cards_retry(ordinal);
}
