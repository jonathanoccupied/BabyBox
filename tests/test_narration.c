// SPDX-License-Identifier: Apache-2.0
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "reading/game.h"

static unsigned ticket,stopped;
static bool reject,locked;
typedef int portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(g) do { (void)(g); assert(!locked); locked=true; } while (0)
#define portEXIT_CRITICAL(g) do { (void)(g); assert(locked); locked=false; } while (0)

static bool app_media_speak(unsigned clip,unsigned token,bool (*open)(unsigned),
                            int (*read)(void *,size_t),void (*close)(void))
{
    assert(!locked && !token && open && read && close);
    ticket=clip;
    return !reject;
}

static void app_media_stop(void)
{
    assert(!locked);
    stopped++;
}

size_t reading_pcm(const reading_cue_t *cue,int16_t **out)
{
    if (!cue) return 0;
    *out=calloc(3,sizeof(**out));
    assert(*out);
    (*out)[2]=120;
    return 3;
}

#include "reading_audio.c"

int main(void)
{
    const reading_cue_t cue={0};
    assert(port_read_aloud(&cue));
    assert(pending.pcm);
    port_stop_narration();
    assert(stopped==1 && !pending.pcm && !begin(ticket));

    assert(port_read_aloud(&cue));
    unsigned old=ticket;
    assert(port_read_aloud(&cue));
    assert(!begin(old) && begin(ticket));
    assert(!pending.pcm && reader.pcm);
    assert(port_read_aloud(&cue));
    assert(!port_read_aloud(NULL));
    port_stop_narration();
    assert(stopped==2 && !pending.pcm && !begin(ticket));
    // The worker alone closes an already opened clip.
    int16_t buf[5];
    assert(audio_read(buf,sizeof(*buf))==2);
    assert(audio_read(buf,sizeof(buf))==4 && buf[1]==120);
    audio_close();
    assert(!reader.pcm);

    reject=true;
    assert(!port_read_aloud(&cue) && !pending.pcm);
    assert(!locked);
    puts("Narration · cancel queued, active and superseded speech PASS");
}
