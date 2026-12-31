// SPDX-License-Identifier: Apache-2.0
// Modified by BabyBox contributors for the BabyBox application.
#include "app_hello.h"
#include "../../app_link/include/app_audio_art.h"
#include "bear_image.h"
#include "gsp_sim_bridge.h"
#include "port.h"
#include "reading_pc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { FIRST_REPLY=0x60000001, REPLY_COUNT=2, ASK_MS=1300, LISTEN_MS=1400, THINK_MS=1300,
       REPLY_MS=1900, SYNTHESIS_MS=420, QUIET_MS=5000, LEVEL_MS=25, MAX_SAMPLES=20000/LEVEL_MS };

// sim_bridge exposes exactly one backend per process. Audio and mic are simulated.
static struct {
    app_hello_handle_t controller;
    FILE *video;
    input_t pending;
    unsigned deadline, remaining, frame_time, first_frame, clip, frame_index, voice_since;
    int messages;
    unsigned turn, volume, duration;
    uint8_t *font;
    size_t font_bytes;
    struct {
        unsigned milliseconds, listen, think;
        uint8_t levels[MAX_SAMPLES];
    } voice[REPLY_COUNT+1];
    bool running, playing, simulate_chat, photo;
} pc;

unsigned port_now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC,&ts);
    return (unsigned)(ts.tv_sec*1000+ts.tv_nsec/1000000);
}

void *port_pixels(void) { return calloc(WIDTH*HEIGHT,2); }
const uint16_t *port_bear(unsigned index) { return bear_image(index); }

unsigned port_voice_level(void)
{
    static const uint8_t syllables[]={0,42,88,55,12,0,18,78,50,22,2,0};
    if (!pc.running || pc.pending.action!=FINISHED) return 0;
    unsigned elapsed=port_now()-pc.voice_since;
    if (pc.voice[pc.turn].milliseconds)
        return elapsed<pc.voice[pc.turn].milliseconds ? pc.voice[pc.turn].levels[elapsed/LEVEL_MS] : 0;
    return syllables[(elapsed/55)%sizeof syllables];
}

bool port_thinking(void)
{
    return pc.simulate_chat && pc.running && pc.pending.action==LISTEN &&
           (int32_t)(pc.deadline-port_now())<=(int32_t)(pc.voice[pc.turn].think ? pc.voice[pc.turn].think : THINK_MS);
}

bool port_preparing_reply(void)
{
    return port_thinking() && (int32_t)(pc.deadline-port_now())<=SYNTHESIS_MS;
}

// Optional test fixture. It contains only speaker levels and turn durations,
// no voice audio, credentials or microphone recordings. Never linked on ESP.
static bool read_levels(const char *path)
{
    FILE *input=fopen(path,"r");
    if (!input) return false;
    bool ok=true;
    for (unsigned i=0; i<=REPLY_COUNT && ok; ++i) {
        unsigned n, listen, think;
        ok=fscanf(input,"%u%u%u",&n,&listen,&think)==3 && n && n<=MAX_SAMPLES &&
           listen<=5000 && think<=30000;
        if (!ok) break;
        pc.voice[i].milliseconds=n*LEVEL_MS;
        pc.voice[i].listen=listen;
        pc.voice[i].think=think;
        for (unsigned j=0; j<n; ++j) {
            unsigned level;
            ok=fscanf(input,"%u",&level)==1 && level<=100;
            if (!ok) break;
            pc.voice[i].levels[j]=level;
        }
    }
    if (!ok) memset(pc.voice,0,sizeof pc.voice);
    return fclose(input)==0 && ok;
}

bool port_init(void)
{
    reading_pc_init();
    const char *file=getenv("BABYBOX_PREVIEW");
    if (file) pc.video=fopen(file,"rb");
    const char *chat=getenv("BABYBOX_SIM_CHAT");
    pc.simulate_chat=chat && !strcmp(chat,"1");
    const char *levels=getenv("BABYBOX_SIM_LEVELS");
    if (pc.simulate_chat && levels && *levels && !read_levels(levels)) {
        fprintf(stderr,"Invalid voice timing fixture\n");
        return false;
    }
    return true;
}

void port_close(void)
{
    reading_pc_close();
    if (pc.video) fclose(pc.video);
    free(pc.font);
    pc.font=NULL;
    pc.font_bytes=0;
}

const uint8_t *port_caption_font(size_t *size)
{
    *size=0;
    FILE *font=fopen(CAPTION_FONT_PATH,"rb");
    if (!font) return NULL;
    bool ok=fseek(font,0,SEEK_END)==0;
    long length=ok ? ftell(font) : 0;
    ok=length>0 && length<=1200000 && fseek(font,0,SEEK_SET)==0;
    pc.font=ok ? malloc((size_t)length) : NULL;
    if (pc.font) pc.font_bytes=fread(pc.font,1,(size_t)length,font);
    if (fclose(font) || !pc.font || pc.font_bytes!=(size_t)length) {
        free(pc.font);
        pc.font=NULL;
        return NULL;
    }
    *size=pc.font_bytes;
    return pc.font;
}

unsigned port_caption(char *dst,size_t capacity)
{
    // Replay partial ASR and output progress on the same timeline as the
    // scripted speaker and microphone. Each update contains complete scalars.
    const char *text="";
    unsigned revision=0;
    if (pc.simulate_chat && pc.running && pc.pending.action==LISTEN) {
        int left=(int32_t)(pc.deadline-port_now());
        bool partial=left>THINK_MS+250;
        if (!pc.turn) text=partial ? "小特，天空" : "小特，天空为什么是蓝色的？";
        else text=partial ? "那晚上" : "那晚上呢？";
        revision=1+2*pc.turn+!partial;
    } else if (pc.simulate_chat && pc.running && pc.pending.action==FINISHED && pc.turn) {
        unsigned elapsed=port_now()-pc.voice_since;
        bool partial=elapsed<730;
        if (pc.turn==1) text=partial ? "太阳光穿过空气，" : "太阳光穿过空气，蓝色的光最容易散开。";
        else text=partial ? "到了晚上，" : "到了晚上，我们就能看到星星啦。";
        revision=5+2*pc.turn+!partial;
    }
    if (capacity) snprintf(dst,capacity,"%s",text);
    return revision;
}
void port_settings(bool active,toy_t state) { (void)active; (void)state; }
bool port_set_volume(unsigned level)
{
    if (level<1 || level>85) return false;
    pc.volume=level;
    return true;
}
unsigned port_messages(void) { return (unsigned)pc.messages; }
int port_tracks(screen_t screen) { return screen==MOVIE ? 0 : 1+(screen==MESSAGES ? pc.messages : 0); }

enum { MOVIE_COUNT=7 };
static const uint16_t palette[MOVIE_COUNT]={0x24d7,0xf348,0x358d,0x875e,0xeab5,0xca89,0x7a1f};

unsigned port_gallery_revision(void) { return 1; }

static unsigned base(unsigned kind)
{
    return kind==VIDEO ? 0 : MOVIE_COUNT*kind;
}

unsigned port_items(unsigned kind,unsigned *ids,unsigned capacity)
{
    if (kind==VIDEO && getenv("BABYBOX_SIM_EMPTY")) return 0;
    unsigned n=capacity<MOVIE_COUNT ? capacity : MOVIE_COUNT;
    for (unsigned i=0;i<n;i++) ids[i]=base(kind)+i+1;
    return n;
}

enum { LOCAL_TRACK_MS=16000 };
unsigned port_local_song_ms(int track) { (void)track; return LOCAL_TRACK_MS; }
bool port_music_asset(unsigned clip,char asset[33])
{
    snprintf(asset,33,"%032x",clip);
    return true;
}

bool port_audio(unsigned clip,app_link_audio_t *out)
{
    static const char *const titles[]={"清晨的小火车","摇篮里的月亮","彩虹小步舞曲","一起去郊游",
        "夏日风铃","云朵的旅行","晚安，星星"};
    static const char *const words[]={"今天的风好温柔呀。","宝贝，记得多喝水。","小特今天认识了新朋友。","",
        "我想和你一起去看海。","我们回来啦！","晚上见，等你回家。"};
    static const char *const formats[]={"MP3","FLAC","WAV","M4A"};
    bool local=clip>=RECORDING_BASE;
    unsigned n=local ? clip-RECORDING_BASE-1 : (clip-1)%MOVIE_COUNT;
    bool music=!local && (clip-1)/MOVIE_COUNT==MUSIC;
    if (!local) port_music_asset(clip,out->asset);
    snprintf(out->title,sizeof out->title,"%s",titles[n%MOVIE_COUNT]);
    snprintf(out->text,sizeof out->text,"%s",local ? "" : words[n%MOVIE_COUNT]);
    snprintf(out->format,sizeof out->format,"%s",formats[n%4]);
    out->ms=music ? (102+n*17)*1000 : local ? 5400 : 8000+1500*n;
    // Deterministic test envelopes. Hardware uses the recorded PCM peaks.
    unsigned seed=clip;
    for (int i=0;i<48;i++) {
        seed=seed*1103515245u+12345u;
        out->peaks[i]=(uint8_t)((seed>>24)/(i%12<2 ? 7 : 1));
    }
    return true;
}

unsigned port_position(unsigned token)
{
    if (pc.pending.token!=token) return 0;
    unsigned left=pc.running ? pc.deadline-port_now() : pc.remaining;
    return left>=pc.duration ? 0 : pc.duration-left;
}

const uint16_t *port_photo(unsigned clip)
{
    static uint16_t image[WIDTH*HEIGHT];
    unsigned n=1+(clip-1)%MOVIE_COUNT;
    uint16_t color=palette[(n-1+PHOTO)%MOVIE_COUNT];
    for (int y=0;y<HEIGHT;y++) for (int x=0;x<WIDTH;x++) {
        int dx=x-68-42*(int)n,dy=y-140;
        int d=dx*dx+dy*dy;
        image[y*WIDTH+x]=d<48*48 ? 0xffd0 : d<56*56 ? 0xffff : color;
    }
    return image;
}

const uint16_t *port_thumbnail(unsigned clip)
{
    // Scaled versions of the simulator's moving test patterns.
    static uint16_t thumbnail[224*224];
    if (!clip) return NULL;
    unsigned kind=(clip-1)/MOVIE_COUNT;
    if (kind==MUSIC || kind==LISTEN) {
        app_audio_art(thumbnail,clip,kind==LISTEN);
        return thumbnail;
    }
    clip=1+(clip-1)%MOVIE_COUNT;
    int cx=44+(int)clip*17;
    uint16_t color=palette[(clip-1+kind)%MOVIE_COUNT];
    int cy=64+(cx-112)*(cx-112)/60;
    for (int y=0;y<224;y++) {
        for (int x=0;x<224;x++) {
            int d=(x-cx)*(x-cx)+(y-cy)*(y-cy);
            thumbnail[y*224+x]=d<19*19 ? 0xffd0 : d<23*23 ? 0xffff : color;
        }
    }
    return thumbnail;
}

void port_preload(unsigned clip) { (void)clip; }

unsigned port_item(unsigned kind,unsigned current,int delta)
{
    if (kind==VIDEO && getenv("BABYBOX_SIM_EMPTY")) return 0;
    unsigned first=base(kind)+1;
    if (!delta || current<first || current>=first+MOVIE_COUNT) return first;
    return first+(current-first+MOVIE_COUNT+delta)%MOVIE_COUNT;
}

input_t port_input(void)
{
    if (!pc.running || (int32_t)(port_now()-pc.deadline)<0) return (input_t){0};
    pc.running=false;
    input_t result=pc.pending;
    if (result.action==SAVED) pc.messages++;
    pc.pending=(input_t){0};
    return result;
}

bool port_frame(uint16_t **buffer)
{
    if (!buffer || !*buffer) return false;
    uint16_t *pixels=*buffer;
    unsigned now=port_now();
    if (!pc.playing || !pc.running || (int32_t)(now-pc.first_frame)<0 || now-pc.frame_time<60)
        return false;
    if (pc.photo && pc.frame_index) return false;
    pc.frame_time=now;
    if (pc.clip==1 && pc.video) {
        if (fread(pixels,2,WIDTH*HEIGHT,pc.video)==WIDTH*HEIGHT) return true;
        rewind(pc.video);
    }
    // Offline simulator only. Distinct backgrounds make swipe direction and
    // frame continuity observable without packaging a test movie on the toy.
    uint16_t background=palette[(pc.clip-1+(pc.photo ? PHOTO : 0))%MOVIE_COUNT];
    int step=(int)(pc.frame_index++%100);
    int cx=70+(step>50 ? 100-step : step)*7;
    int cy=125+(cx-240)*(cx-240)/128;
    for (int y=0;y<HEIGHT;y++) {
        for (int x=0;x<WIDTH;x++) {
            int d=(x-cx)*(x-cx)+(y-cy)*(y-cy);
            pixels[y*WIDTH+x]=d<48*48 ? 0xffd0 : d<56*56 ? 0xffff : background;
        }
    }
    return true;
}

bool port_effect(toy_t state)
{
    unsigned now=port_now();
    if (pc.simulate_chat && state.fx==IDLE && state.screen==ASK && state.mic==COMMAND) {
        // Share the media event slot so navigation cancels any scripted turn.
        bool answer=state.reply_turns<REPLY_COUNT;
        pc.pending=(input_t){answer ? LISTEN : TIMEOUT,state.token,
                             answer ? FIRST_REPLY+state.reply_turns : 0};
        pc.turn=answer ? state.reply_turns : REPLY_COUNT;
        unsigned wait=pc.voice[pc.turn].milliseconds ?
            pc.voice[pc.turn].listen+pc.voice[pc.turn].think : LISTEN_MS+THINK_MS;
        pc.deadline=now+(answer ? wait : QUIET_MS);
        pc.playing=false;
        pc.running=true;
        return true;
    }
    if (state.screen!=LESSON) reading_pc_stop();
    if (state.fx==IDLE) return true;
    if (state.fx==HOLD) {
        if (pc.running) pc.remaining=pc.deadline-now;
        pc.running=false;
        return true;
    }
    if (state.fx==CONTINUE) {
        pc.deadline=now+pc.remaining;
        pc.running=true;
        return true;
    }
    pc.playing=state.fx==PLAY && state.screen==MOVIE;
    if (pc.playing) {
        pc.clip=state.clip;
        pc.photo=state.photo;
        pc.frame_index=0;
        pc.first_frame=now+180;
        if (pc.video) rewind(pc.video);
    }
    pc.running=state.fx!=STOP;
    pc.voice_since=now;
    pc.pending=(input_t){FINISHED,state.token,0};
    pc.turn=0;
    unsigned delay=550;
    if (pc.simulate_chat && state.fx==SAY && state.screen==ASK)
        delay=pc.voice[0].milliseconds ? pc.voice[0].milliseconds : ASK_MS;
    if (state.fx==COMMIT) {
        pc.pending.action=SAVED;
        delay=200;
    } else if (state.fx==CAPTURE) {
        pc.pending.action=AUTO_STOP;
        delay=20000;
    } else if (state.fx==PLAY) {
        bool answer=pc.simulate_chat && state.screen==MESSAGES &&
                    state.clip>=FIRST_REPLY && state.clip<FIRST_REPLY+REPLY_COUNT;
        if (answer) {
            pc.turn=1+state.clip-FIRST_REPLY;
            delay=pc.voice[pc.turn].milliseconds ? pc.voice[pc.turn].milliseconds : REPLY_MS;
        } else if (toy_audio(state)) {
            app_link_audio_t info={0};
            port_audio(state.clip,&info);
            delay=info.ms;
        } else delay=pc.playing ? (pc.photo ? 550 : 9000) : LOCAL_TRACK_MS;
    }
    pc.duration=delay;
    unsigned offset=state.fx==PLAY && state.screen==SONG && state.start_ms<delay ? state.start_ms : 0;
    pc.deadline=now+delay-offset;
    return true;
}

esp_gsp_err_t gsp_bridge_app_init(esp_gsp_handle_t ui)
{
    return app_hello_create(ui,&pc.controller);
}

void gsp_bridge_app_deinit(esp_gsp_handle_t ui)
{
    (void)ui;
    if (app_hello_destroy(&pc.controller)!=ESP_GSP_OK) fprintf(stderr,"Host shutdown failed\n");
}
