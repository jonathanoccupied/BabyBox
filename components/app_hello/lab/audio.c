// SPDX-License-Identifier: Apache-2.0
#include "audio.h"
#include "../reading/game.h"
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

// An independent IMA ADPCM stream per cue, low nibble first. Both predictor
// and index start at zero, so playback never depends on the previous sound.
static const uint16_t steps[]={
    7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,
    60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,
    307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,
    1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,
    4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,
    12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767
};
static const int8_t change[]={-1,-1,-1,-1,2,4,6,8};

static uint8_t mulaw(int pcm)
{
    // The reading speaker port consumes G.711 µ-law at 8 kHz.
    unsigned magnitude=(unsigned)abs(pcm)+132;
    if (magnitude>32767) magnitude=32767;
    unsigned e=0;
    while (magnitude>=256) { magnitude>>=1; ++e; }
    unsigned mantissa=(magnitude>>3)&15;
    return (uint8_t)~((pcm<0 ? 128 : 0)|(e<<4)|mantissa);
}

static void decode(const uint8_t *src,unsigned samples,uint8_t *dest)
{
    int pcm=0,index=0;
    for (unsigned i=0;i<samples;i++) {
        unsigned code=(src[i/2]>>(4*(i%2)))&15;
        int step=steps[index];
        int delta=(step>>3);
        if (code&1) delta+=step>>2;
        if (code&2) delta+=step>>1;
        if (code&4) delta+=step;
        pcm+=code&8 ? -delta : delta;
        if (pcm>32767) pcm=32767;
        if (pcm< -32768) pcm=-32768;
        index+=change[code&7];
        if (index<0) index=0;
        if (index>88) index=88;
        dest[i]=mulaw(pcm);
    }
}

// UI task only. The three optional alternates are local to this device.
// Keep consecutive replays identical and separate named encouragements.
static unsigned variation(lab_cue_t cue)
{
    static unsigned round,awards,selected;
    static lab_cue_t previous=LAB_CUE_COUNT;
    if (cue==previous) return selected;
    previous=cue;
    selected=cue;
    if (cue==LAB_WELCOME && round++%3==0) selected=LAB_CUE_COUNT;
    if ((cue==LAB_DING || cue==LAB_LEVEL) && awards++%3==1)
        selected=LAB_CUE_COUNT+(cue==LAB_DING ? 1 : 2);
    return selected;
}

static phrase_t find_cue(lab_cue_t cue,bool standard)
{
    size_t bytes=0;
    const uint8_t *p=port_lab_audio(&bytes);
    if (!p || bytes<4) return (phrase_t){0};
    bool local=!memcmp(p,"LA02",4);
    if (!local && memcmp(p,"LA01",4)) return (phrase_t){0};
    unsigned count=LAB_CUE_COUNT+(local ? 3 : 0);
    unsigned index=local && !standard ? variation(cue) : (unsigned)cue;
    p+=4;
    bytes-=4;
    phrase_t selected={0};
    for (unsigned i=0;i<count;i++) {
        if (bytes<2) return (phrase_t){0};
        unsigned n=p[0]+256u*p[1];
        // Two samples per byte, up to the speaker's four-second limit.
        if (n<400 || n>16000 || n>bytes-2) return (phrase_t){0};
        if (i==index) selected=(phrase_t){p+2,n};
        p+=n+2;
        bytes-=n+2;
    }
    return bytes ? (phrase_t){0} : selected;
}

static bool play(phrase_t src)
{
    if (!src.bytes) return false;
    unsigned samples=2*src.len;
    uint8_t *data=malloc(samples);
    if (!data) return false;
    decode(src.bytes,samples,data);
    // port_read_aloud copies the samples synchronously into the media queue.
    reading_cue_t voice={.parts={{data,samples}},.count=1};
    bool ok=port_read_aloud(&voice);
    free(data);
    return ok;
}

bool lab_say(lab_cue_t cue)
{
    return (unsigned)cue<LAB_CUE_COUNT && play(find_cue(cue,false));
}

static bool play_bank(const uint8_t *p,size_t bytes,const char *header,size_t budget,
                      unsigned count,unsigned index)
{
    if (index>=count || !p || bytes<4 || bytes>budget || memcmp(p,header,4)) return false;
    p+=4;
    bytes-=4;
    phrase_t selected={0};
    for (unsigned i=0;i<count;++i) {
        if (bytes<6) return false;
        unsigned n=p[0]+256u*p[1];
        if (n<400 || n>16000 || n>bytes-6) return false;
        if (i==index) {
            const uint8_t *c=p+2+n;
            uint32_t expected=c[0] | (uint32_t)c[1]<<8 | (uint32_t)c[2]<<16 | (uint32_t)c[3]<<24;
            if (crc32(0,p,n+2)!=expected) return false;
            selected=(phrase_t){p+2,n};
        }
        p+=n+6;
        bytes-=n+6;
    }
    return !bytes && play(selected);
}

bool lab_say_hint(unsigned index)
{
    size_t bytes=0;
    const uint8_t *p=port_lab_hints(&bytes);
    return play_bank(p,bytes,"LH01",410000,41,index);
}

bool lab_say_story(unsigned index)
{
    size_t bytes=0;
    const uint8_t *p=port_story_audio(&bytes);
    return play_bank(p,bytes,"ST01",196000,13,index);
}

bool lab_chime(void)
{
    // Only the standard bell has a full 440 ms impact before the words.
    phrase_t ding=find_cue(LAB_DING,true);
    if (ding.len<1760) return false;
    return play((phrase_t){ding.bytes,1760});
}
