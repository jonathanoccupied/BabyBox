// SPDX-License-Identifier: Apache-2.0
#include "game.h"
#include <stdlib.h>
#include <string.h>

static unsigned number(const uint8_t *p)
{
    return p[0] | (unsigned)p[1]<<8 | (unsigned)p[2]<<16 | (unsigned)p[3]<<24;
}

static bool valid_word(const uint8_t *p,unsigned *length)
{
    unsigned i=0;
    for (;i<12 && p[i];i+=3) {
        if (p[i]<0xe4 || p[i]>0xe9 || (p[i+1]&0xc0)!=0x80 || (p[i+2]&0xc0)!=0x80) return false;
        if ((p[i]==0xe4 && p[i+1]<0xb8) || (p[i]==0xe9 && p[i+1]>=0xc0)) return false;
    }
    *length=i/3;
    return i>0 && !p[i];
}

static bool valid_paths(card_t *card,size_t bytes)
{
    const uint8_t *p=card->paths;
    card->strokes=0;
    for (unsigned i=0;i<card->length;i++) {
        if (!bytes || !*p || *p>48) return false;
        unsigned strokes=*p++;
        bytes--;
        card->strokes+=strokes;
        for (unsigned j=0;j<strokes;j++) {
            if (!bytes || !*p || bytes<1+2u*(*p)) return false;
            unsigned n=1+2u*(*p);
            bytes-=n;
            p+=n;
        }
    }
    return !bytes;
}

bool lesson_pack(lesson_t *g,const uint8_t *p,size_t size)
{
    if (!p || size<8 || size>DECK_BYTES || memcmp(p,"HZ01",4)) return false;
    unsigned count=number(p+4);
    if (count<ROUND_SIZE || count>DECK_LIMIT) return false;
    p+=8;
    size-=8;
    for (unsigned i=0;i<count;i++) {
        card_t item={.word=(const char *)p};
        if (size<24 || p[15]>1 || !valid_word(p,&item.length)) return false;
        for (unsigned j=0;j<i;j++) if (!strcmp(g->cards[j].word,item.word)) return false;
        item.review=p[15]!=0;
        unsigned n=number(p+16), sound=number(p+20);
        size-=24;
        p+=24;
        if (n>16384 || sound<800 || sound>32000 || size<n+sound) return false;
        item.paths=p;
        if (!valid_paths(&item,n)) return false;
        item.sound=(phrase_t){p+n,sound};
        g->cards[i]=item;
        p+=n+sound;
        size-=n+sound;
    }
    if (size) return false;
    g->count=count;
    return true;
}

bool lesson_open(lesson_t *g,const uint8_t *src,size_t len)
{
    if (!src || len<8 || memcmp(src,"RE01",4)) return false;
    unsigned bytes=number(src+4);
    src+=8;
    len-=8;
    if (bytes>len || !lesson_pack(g,src,bytes)) return false;
    g->starter=src;
    g->starter_size=bytes;
    src+=bytes;
    len-=bytes;
    for (unsigned i=0;i<CUE_COUNT;i++) {
        if (len<4) return false;
        unsigned n=number(src);
        if (n<800 || n>32000 || n>len-4) return false;
        g->cues[i]=(phrase_t){src+4,n};
        src+=4+n;
        len-=4+n;
    }
    return !len;
}

// G.711 µ-law is a quarter the size of the 16 kHz speaker stream. Interpolate
// between 8 kHz samples while constructing a command owned by the audio worker.
static int sample(uint8_t code)
{
    unsigned u=(unsigned)(uint8_t)~code;
    int magnitude=(int)((((u&15)<<3)+132)<<((u>>4)&7))-132;
    return u&128 ? -magnitude : magnitude;
}

size_t reading_pcm(const reading_cue_t *cue,int16_t **out)
{
    *out=NULL;
    if (!cue || !cue->count || cue->count>5) return 0;
    // Leave room for the child to hear the target word as a separate sound.
    enum { PAUSE=800, FADE=40 }; // 100 ms, 5 ms at 8 kHz
    size_t n=(cue->count-1)*PAUSE;
    for (unsigned i=0;i<cue->count;i++) {
        if (!cue->parts[i].bytes || !cue->parts[i].len || cue->parts[i].len>32000) return 0;
        n+=cue->parts[i].len;
    }
    if (!n || n>80000) return 0;
    int16_t *dst=malloc(2*n*sizeof(*dst));
    if (!dst) return 0;
    *out=dst;
    int last=0;
    for (unsigned i=0;i<cue->count;i++) {
        const phrase_t part=cue->parts[i];
        if (i) {
            memset(dst,0,2*PAUSE*sizeof(*dst));
            dst+=2*PAUSE;
            last=0;
        }
        for (unsigned j=0;j<part.len;j++) {
            int v=sample(part.bytes[j]);
            if (cue->count>1) {
                if (j<FADE) v=v*(int)j/FADE;
                if (part.len-j<=FADE) v=v*(int)(part.len-j-1)/FADE;
            }
            *dst++=(int16_t)((last+v)/2);
            *dst++=(int16_t)v;
            last=v;
        }
    }
    return 2*n;
}
