// SPDX-License-Identifier: Apache-2.0
#include "reading/game.h"
#include "lab/audio.h"
#include "app_media.h"
#include "freertos/FreeRTOS.h"
#include <stdlib.h>
#include <string.h>

// A post can be superseded before the media worker opens it. The UI owns
// 'pending' until open atomically moves it to the worker's private reader.
typedef struct {
    int16_t *pcm;
    size_t count,cursor;
    unsigned number;
} utterance_t;
static portMUX_TYPE guard=portMUX_INITIALIZER_UNLOCKED;
static utterance_t pending,reader;
static unsigned sequence;

static bool begin(unsigned number)
{
    portENTER_CRITICAL(&guard);
    bool accept=pending.number==number && pending.pcm;
    if (accept) {
        reader=pending;
        pending=(utterance_t){0};
    }
    portEXIT_CRITICAL(&guard);
    return accept;
}

static int audio_read(void *dst,size_t bytes)
{
    size_t remaining=reader.count-reader.cursor;
    size_t n=bytes/2<remaining ? bytes/2 : remaining;
    memcpy(dst,reader.pcm+reader.cursor,n*2);
    reader.cursor+=n;
    return (int)(n*2);
}

static void audio_close(void)
{
    free(reader.pcm);
    reader=(utterance_t){0};
}

static void discard_pending(void)
{
    portENTER_CRITICAL(&guard);
    int16_t *old=pending.pcm;
    pending=(utterance_t){0};
    portEXIT_CRITICAL(&guard);
    free(old);
}

void port_stop_narration(void)
{
    // Only a reader that has already opened can still own PCM at this point.
    discard_pending();
    app_media_stop();
}

bool port_read_aloud(const reading_cue_t *cue)
{
    int16_t *pcm=NULL;
    size_t count=reading_pcm(cue,&pcm);
    if (!count) return false;
    if (!++sequence) ++sequence;
    portENTER_CRITICAL(&guard);
    int16_t *old=pending.pcm;
    pending=(utterance_t){.pcm=pcm,.count=count,.number=sequence};
    portEXIT_CRITICAL(&guard);
    free(old);
    // Learning has no automatic media-completion transition. The UI uses
    // a separate token domain and a monotonic clock for the pen.
    if (app_media_speak(sequence,0,begin,audio_read,audio_close)) return true;
    discard_pending();
    return false;
}
