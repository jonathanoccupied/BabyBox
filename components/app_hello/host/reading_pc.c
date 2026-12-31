// SPDX-License-Identifier: Apache-2.0
#include "reading_pc.h"
#include "reading/game.h"
#include "lab/audio.h"
#include "../../app_link/include/learning_link.h"
#include <AudioToolbox/AudioToolbox.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// One in-process simulator. Fixtures are optional, test-only and never sent
// to the paired family server. A local harness can feed back its next deck.
static struct {
    uint8_t *course,*pictures,*lab,*hints,*explore,*story;
    size_t count,bytes,lab_size,hint_size,explore_size,story_size;
    bool silent;
    AudioQueueRef output;
} preview;

// Automated runs can still verify the real decoder without opening a speaker.
void reading_pc_init(void)
{
    const char *setting=getenv("BABYBOX_SIM_SILENT");
    preview.silent=setting && !strcmp(setting,"1");
    if (preview.silent) fprintf(stderr,"sim-audio silent\n");
}

static uint8_t *load_file(const char *name,size_t *n)
{
    FILE *file=fopen(name,"rb");
    if (!file) return NULL;
    uint8_t *data=malloc(DECK_BYTES);
    if (data) *n=fread(data,1,DECK_BYTES,file);
    bool ok=data && feof(file) && !ferror(file);
    if (fclose(file) || !ok) { free(data); return NULL; }
    return data;
}

const uint8_t *port_story_audio(size_t *size)
{
    if (!preview.story) preview.story=load_file(STORY_PATH,&preview.story_size);
    *size=preview.story_size;
    return preview.story;
}

const uint8_t *port_lab_hints(size_t *size)
{
    if (!preview.hints) preview.hints=load_file(LAB_HINT_PATH,&preview.hint_size);
    *size=preview.hint_size;
    return preview.hints;
}

const uint8_t *port_lab_audio(size_t *size)
{
    if (!preview.lab) preview.lab=load_file(LAB_AUDIO_PATH,&preview.lab_size);
    *size=preview.lab_size;
    return preview.lab;
}

const uint8_t *port_explore(size_t *size)
{
    if (!preview.explore) preview.explore=load_file(EXPLORE_PATH,&preview.explore_size);
    *size=preview.explore_size;
    return preview.explore;
}

const uint8_t *port_course(size_t *size)
{
    if (!preview.course) preview.course=load_file(READING_PATH,&preview.count);
    *size=preview.count;
    return preview.course;
}

const uint8_t *port_pictures(size_t *size)
{
    if (!preview.pictures) preview.pictures=load_file(PICTURES_PATH,&preview.bytes);
    *size=preview.bytes;
    return preview.pictures;
}

size_t learning_deck(void *dst,size_t capacity,unsigned *rev)
{
    const char *name=getenv("BABYBOX_SIM_DECK");
    if (!name) return 0;
    FILE *f=fopen(name,"rb");
    if (!f) return 0;
    size_t used=fread(dst,1,capacity,f);
    bool ok=feof(f) && !ferror(f);
    if (fclose(f) || !ok) return 0;
    unsigned version=1;
    const uint8_t *p=dst;
    for (size_t i=0;i<used;i++) version=version*31+p[i];
    *rev=version;
    return used;
}

bool learning_result(const char *term,bool hint,bool preview)
{
    const char *name=getenv("BABYBOX_SIM_ANSWERS");
    if (!name) return true;
    FILE *out=fopen(name,"a");
    if (!out) return false;
    bool ok=fprintf(out,"%s\t%d\t%d\n",term,hint,preview)>0;
    return fclose(out)==0 && ok;
}

static void completed(void *ctx,AudioQueueRef queue,AudioQueueBufferRef buffer)
{
    (void)ctx;
    AudioQueueFreeBuffer(queue,buffer);
}

void reading_pc_stop(void)
{
    if (preview.output && AudioQueueStop(preview.output,true)!=noErr)
        fprintf(stderr,"Cannot stop simulator speech\n");
}

void port_stop_narration(void) { reading_pc_stop(); }

void reading_pc_close(void)
{
    reading_pc_stop();
    if (preview.output) AudioQueueDispose(preview.output,true);
    free(preview.course);
    free(preview.pictures);
    free(preview.lab);
    free(preview.hints);
    free(preview.explore);
    free(preview.story);
    memset(&preview,0,sizeof preview);
}

bool port_read_aloud(const reading_cue_t *cue)
{
    int16_t *pcm=NULL;
    size_t n=reading_pcm(cue,&pcm);
    if (!n) return false;
    if (preview.silent) {
        fprintf(stderr,"sim-audio samples=%zu\n",n);
        free(pcm);
        return true;
    }
    reading_pc_stop();
    AudioStreamBasicDescription fmt={.mSampleRate=16000,.mFormatID=kAudioFormatLinearPCM,
        .mFormatFlags=kLinearPCMFormatFlagIsSignedInteger|kLinearPCMFormatFlagIsPacked,
        .mBytesPerPacket=2,.mFramesPerPacket=1,.mBytesPerFrame=2,.mChannelsPerFrame=1,.mBitsPerChannel=16};
    if (!preview.output && AudioQueueNewOutput(&fmt,completed,NULL,NULL,NULL,0,&preview.output)!=noErr) {
        free(pcm);
        return false;
    }
    AudioQueueBufferRef b=NULL;
    if (AudioQueueAllocateBuffer(preview.output,(UInt32)(n*2),&b)!=noErr) { free(pcm); return false; }
    memcpy(b->mAudioData,pcm,n*2);
    free(pcm);
    b->mAudioDataByteSize=(UInt32)(n*2);
    if (AudioQueueEnqueueBuffer(preview.output,b,0,NULL)!=noErr) {
        AudioQueueFreeBuffer(preview.output,b);
        return false;
    }
    return AudioQueueStart(preview.output,NULL)==noErr;
}
