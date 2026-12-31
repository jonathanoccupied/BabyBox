// SPDX-License-Identifier: Apache-2.0
// Inspect an actual firmware library and produce an optional 16 kHz mono
// audition using the board decoder, never a network synthesizer.
#include "reading/game.h"
#include "library.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t media[0x380001],course[DECK_BYTES],expected[DECK_BYTES];

static size_t load(const char *path,uint8_t *dst,size_t max)
{
    FILE *fp=fopen(path,"rb");
    assert(fp);
    size_t n=fread(dst,1,max,fp);
    assert(feof(fp) && !ferror(fp) && !fclose(fp));
    return n;
}

static void play(FILE *fp,reading_cue_t cue)
{
    int16_t *decoded=NULL;
    size_t n=reading_pcm(&cue,&decoded);
    assert(n>0 && n<=160000 && decoded);
    static const int16_t pause[4800];
    assert(fwrite(decoded,sizeof(*decoded),n,fp)==n);
    assert(fwrite(pause,sizeof(*pause),4800,fp)==4800);
    free(decoded);
}

int main(int argc,char **argv)
{
    assert(argc==3);
    library_t lib={0};
    assert(library_open(&lib,media,load(argv[1],media,sizeof media)));
    clip_t clip=library_get(&lib,6,0,"reading");
    size_t n=library_course_size(clip);
    assert(library_read_course(clip,course,n));
    assert(load("media/reading.bin",expected,sizeof expected)==n);
    assert(!memcmp(course,expected,n));
    lesson_t g={0};
    assert(lesson_open(&g,course,n) && g.count==9);
    FILE *fp=fopen(argv[2],"wb");
    assert(fp);
    phrase_t fish=g.cards[0].sound,mountain=g.cards[1].sound;
    play(fp,(reading_cue_t){{g.cues[1],fish},2});
    play(fp,(reading_cue_t){{g.cues[2],mountain,g.cues[3],fish},4});
    play(fp,(reading_cue_t){{g.cues[8],fish},2});
    play(fp,(reading_cue_t){{g.cues[0],g.cards[3].sound},2});
    play(fp,(reading_cue_t){{g.cues[4],g.cards[3].sound},2});
    assert(!fclose(fp));
    printf("Firmware library %zu -> %zu bytes, identical starter and replay PASS\n",clip.length,n);
}
