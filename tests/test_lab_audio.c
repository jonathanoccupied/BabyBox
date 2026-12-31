// SPDX-License-Identifier: Apache-2.0
#include "lab/audio.h"
#include "reading/game.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t pack[150000];
static unsigned played_bytes;
static size_t available;
static bool missing, reject;
static unsigned plays;
static FILE *monitor;

const uint8_t *port_lab_audio(size_t *bytes)
{
    *bytes=available;
    return missing ? NULL : pack;
}

bool port_read_aloud(const reading_cue_t *cue)
{
    // Use the portable speaker decoder and check every complete 16 kHz waveform.
    assert(cue->count==1);
    played_bytes=cue->parts[0].len;
    int16_t *pcm=NULL;
    size_t samples=reading_pcm(cue,&pcm);
    assert(pcm && samples>=7040 && samples<=64000);
    size_t audible=0, clipped=0;
    for (size_t i=0;i<samples;i++) {
        audible+=abs(pcm[i])>256;
        clipped+=abs(pcm[i])>31000;
    }
    assert(audible>samples/12 && clipped<samples/500);
    if (monitor) assert(fwrite(pcm,sizeof(*pcm),samples,monitor)==samples);
    free(pcm);
    ++plays;
    return !reject;
}

static void malformed(void)
{
    missing=true;
    assert(!lab_say(LAB_WELCOME));
    missing=false;
    assert(!lab_say(LAB_CUE_COUNT) && !lab_say((lab_cue_t)-1));
    uint8_t magic=pack[0];
    pack[0]='X';
    assert(!lab_say(LAB_DING));
    pack[0]=magic;
    size_t size=available;
    for (available=0;available<32;available++) assert(!lab_say(LAB_WELCOME));
    available=size-1;
    assert(!lab_say(LAB_SMALL));
    available=size+1;
    assert(!lab_say(LAB_WELCOME));
    available=size;
    uint8_t saved[2]={pack[4],pack[5]};
    pack[4]=pack[5]=255;
    assert(!lab_say(LAB_WELCOME));
    pack[4]=pack[5]=0;
    assert(!lab_say(LAB_ROLL));
    memcpy(pack+4,saved,2);
    assert(!plays);
}

static void variations(void)
{
    reject=false;
    unsigned first=pack[4]+256u*pack[5];
    unsigned second=pack[6+first]+256u*pack[7+first];
    assert(first!=second);
    for (int n=0;n<3;n++) {
        memcpy(pack+available,pack+6+first,second+2);
        available+=second+2;
    }
    pack[3]='2';
    available--;
    assert(!lab_say(LAB_LEVEL));
    ++available;
    int variations=0;
    for (int i=0;i<12;i++) {
        assert(lab_say(LAB_WELCOME));
        if (played_bytes==second*2) variations++;
        else assert(played_bytes==first*2);
        assert(lab_say(LAB_LEVEL));
        assert(lab_say(LAB_DING));
    }
    assert(variations>0 && variations<7);
}

int main(int argc,char **argv)
{
    FILE *f=fopen("media/lab.bin","rb");
    assert(f);
    available=fread(pack,1,sizeof pack,f);
    assert(available>10000 && available<=99000 && !memcmp(pack,"LA01",4));
    assert(!ferror(f) && feof(f) && !fclose(f));
    malformed();
    if (argc==2) {
        monitor=fopen(argv[1],"wb");
        assert(monitor);
    }
    for (unsigned i=0;i<LAB_CUE_COUNT;i++) assert(lab_say((lab_cue_t)i));
    assert(plays==LAB_CUE_COUNT);
    assert(lab_chime() && played_bytes==3520);
    --plays;
    if (monitor) {
        assert(!fclose(monitor));
        monitor=NULL;
    }
    reject=true;
    assert(!lab_say(LAB_LEVEL) && plays==LAB_CUE_COUNT+1);
    printf("Lab audio: %u audible prompts, %zu bytes, malformed packs and failed output PASS\n",
           LAB_CUE_COUNT,available);
    variations();
    return 0;
}
