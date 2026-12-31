#include "app_link.h"
#include "link_internal.h"
#include "volc_voice.h"
#include "media_sync.h"
#include "toy_memory.h"
#include "key.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define ANSWER "{\"choices\":[{\"finish_reason\":\"stop\",\"message\":{\"role\":\"assistant\",\"content\":\"磁力托着车。\"}}]}"
#define VIDEO "{\"choices\":[{\"finish_reason\":\"tool_calls\",\"message\":{\"role\":\"assistant\",\"tool_calls\":[{\"type\":\"function\",\"function\":{\"name\":\"play_media\",\"arguments\":\"{\\\"kind\\\":\\\"video\\\",\\\"query\\\":\\\"磁悬浮\\\"}\"}}]}}]}"
static bool paired, ask_agent;
static int64_t now=10000000;
static int64_t asr_lag, model_lag, voice_lag, model_until, voice_until;
static bool cancel_model;
static char subtitle[769];
void caption_set(const char *s) { snprintf(subtitle,sizeof subtitle,"%s",s); }
void caption_progress(const char *s,size_t bytes,size_t total,bool complete)
{
    (void)complete;
    assert(bytes<=total);
    caption_set(s);
}
static asr_result_t nas_status;
static bool cancel_asr, expire_asr;
static int direct_calls;
asr_result_t agent_transcribe_result(const int16_t *pcm,size_t count,int64_t end,bool (*active)(void),char *dst,size_t cap)
{
    (void)pcm;(void)count;(void)end;
    assert(active());
    if (nas_status==ASR_TEXT) snprintf(dst,cap,"%s",ask_agent ? "喜欢什么颜色" : "音量");
    now+=asr_lag;
    if (cancel_asr) app_link_end_dialogue();
    return nas_status;
}
bool link_agent_enabled(void) { return paired; }
int agent_turn(const char *s,unsigned session,int64_t deadline,bool (*active)(void),
               unsigned *clip,char *answer,size_t cap)
{
    (void)session;
    assert(active() && deadline>0 && !strcmp(s,subtitle));
    model_until=deadline;
    now+=model_lag;
    if (cancel_model) app_link_end_dialogue();
    if (!strcmp(s,"音量")) { *clip=40;return 27; }
    snprintf(answer,cap,"蓝色。");return 0;
}
static const char *phrase="你好", *res=ANSWER;
static int setups, chats, preparing, synthesis;
static bool (*network_active)(void);
static bool route_live=true;
static bool check_route(void) {return route_live;}
void volc_on_turn_active(bool (*active)(void)) { network_active=active; }
static void reply_started(void)
{
    assert(preparing==synthesis);
    ++preparing;
}
static bool online=true,fail_tts,cancel;
static unsigned char storage[512];
static size_t saved;
int64_t esp_timer_get_time(void) { return now; }
bool app_link_online(void) {return online;}
int nvs_open(const char *ns,int mode,int *h)
{
    assert(!strcmp(ns,"xt_voice"));
    if (!saved && !mode) return ESP_ERR_NVS_NOT_FOUND;
    *h=1;
    return ESP_OK;
}
int nvs_get_blob(int h,const char *key,void *dst,size_t *n)
{
    (void)h;(void)key;
    if (!saved) return ESP_ERR_NVS_NOT_FOUND;
    assert(*n>=saved); memcpy(dst,storage,saved); *n=saved; return ESP_OK;
}
int nvs_set_blob(int h,const char *key,const void *data,size_t n)
{
    (void)h;(void)key; assert(n<=sizeof storage);memcpy(storage,data,n);saved=n;return ESP_OK;
}
int nvs_commit(int h){(void)h;return ESP_OK;}
void nvs_close(int h){(void)h;}
int link_setup(void *dst,size_t bytes)
{
    setups++;
    return snprintf(dst,bytes,"%s",setups==1 ? "{}" : "{\"speech\":\"speech\",\"ark\":\"ark\"}");
}
asr_result_t volc_asr_result(int64_t until,const char *key,const int16_t *pcm,size_t count,char *s,size_t n)
{
    assert(until > now && until <= now + 13500000);
    assert(!strcmp(key,"speech") && count && pcm && preparing==synthesis);
    ++direct_calls;
    if (expire_asr) now=until;
    if (!phrase) return ASR_FAILED;
    if (!*phrase) return ASR_EMPTY;
    snprintf(s,n,"%s",phrase);return ASR_TEXT;
}
char *volc_chat(int64_t until,const char *key,const char *body)
{
    assert(until > now && until <= now + 13500000);
    assert(!strcmp(key,"ark") && strstr(body,phrase));
    chats++;
    if (cancel) app_link_end_dialogue();
    if (!res) return NULL;
    char *copy=malloc(strlen(res)+1);strcpy(copy,res);return copy;
}
static enum { SHORT, NORMAL, CUT, REROUTE, HOME, STARVE, CLOSE_EARLY, EXPIRE, SILENT, INTRO } mode;
static unsigned early_id;
static int notices;

static bool gap;
static volc_output_t *delayed_audio;
static int64_t deliver_at;
void vTaskDelay(unsigned ticks)
{
    assert(ticks==1);
    now+=10000;
    if (delayed_audio && now>=deliver_at) {
        volc_output_t *out=delayed_audio;
        delayed_audio=NULL;
        memset(out->pcm+4800,2,800);
        out->bytes=5600;
        assert(out->progress(out->context));
    }
}
static bool ready(unsigned clip)
{
    assert(clip>=0x60000000 && clip<=0x7ffffffe && !early_id);
    early_id=clip;
    notices++;
    if (mode==REROUTE) return false;
    assert(reply_open(clip));
    unsigned char block[800];
    for (int i=0;i<6;i++) {
        assert(reply_read(block,sizeof block)==800);
        for (unsigned j=0;j<sizeof block;j++) assert(block[j]==(mode==INTRO ? 0 : 1));
    }
    assert(network_active());
    if (mode==HOME) {
        app_link_end_dialogue();
        assert(!network_active());
    }
    if (gap) {
        assert(delayed_audio);
        assert(reply_read(block,sizeof block)==800 && block[0]==2);
        assert(!delayed_audio && now==deliver_at);
        reply_close();
    }
    if (mode==CLOSE_EARLY) reply_close();
    if (mode==STARVE) {
        int64_t started=now;
        assert(reply_read(block,sizeof block)==-1 && now-started<=500000);
    }
    return true;
}

bool volc_tts_stream(int64_t until,const char *key,const char *text,volc_output_t *out)
{
    assert(until > now && until <= now + 13500000);
    assert(!strcmp(key,"speech") && *text);
    ++synthesis;
    assert(preparing==synthesis); // Must fire before TTS, including failure.
    if (fail_tts) return false;
    out->pcm=malloc(5600);
    memset(out->pcm,mode==SILENT || mode==INTRO ? 0 : 1,4800);
    out->bytes=8;
    if (!out->progress(out->context)) return false;
    assert(!early_id);
    if (mode==SHORT) return true;
    out->bytes=4800;
    if (!out->progress(out->context)) return false;
    if (mode==SILENT || mode==INTRO) {
        assert(!early_id);
        if (mode==SILENT) return true;
        memset(out->pcm+4800,1,800);
        out->bytes=5600;
        return out->progress(out->context);
    }
    assert(early_id);
    if (mode==CUT) return false;
    if (mode==EXPIRE) now=until;
    out->bytes=5600;
    memset(out->pcm+4800,2,800);
    return out->progress(out->context);
}
bool link_speak(const char *text,int64_t end,bool (*active)(void),volc_output_t *out)
{
    assert(paired && !strcmp(text,"蓝色。") && end>now && active());
    ++synthesis;
    voice_until=end;
    now+=voice_lag;
    if (gap) {
        out->pcm=malloc(5600);
        memset(out->pcm,1,4800);
        out->bytes=4800;
        deliver_at=now+700000;
        delayed_audio=out;
        return out->progress(out->context);
    }
    out->pcm=malloc(8);
    memset(out->pcm,1,8);
    out->bytes=8;
    return out->progress(out->context);
}
void toy_memory_end_turns(void) {}
bool toy_memory_turn(const char *input,char *reply,size_t n)
{
    if (strcmp(input,"我喜欢蓝色")) return false;
    snprintf(reply,n,"记住啦。");return true;
}
bool toy_memory_is_private(const char *input){return strstr(input,"地址")!=NULL;}
void toy_memory_context(const char *input,char *out,size_t n){(void)input;(void)n;*out=0;}
static bool pending;
bool media_has_choices(void){return pending;}
void media_clear_choices(void){pending=false;}
int media_followup(const char *spoken,unsigned *clip)
{
    if (!pending || strcmp(spoken,"第一个。")) return 0;
    *clip=21;
    return 2;
}
int media_select(int kind,const char *query,unsigned *clip)
{
    if (!strcmp(query,"小火车") || !strcmp(query,"火箭")) { *clip=0; return 20; }
    pending=true;
    assert(kind==2 && !strcmp(query,"磁悬浮")); *clip=21;return kind;
}
static void slow_turn_tests(void)
{
    int16_t pcm[50]={0};
    unsigned clip=0;
    int64_t start=now;
    asr_lag=7800000;
    model_lag=11800000;
    voice_lag=8600000;
    assert(app_link_recognize(pcm,50,&clip)==4 && clip);
    assert(model_until==start+asr_lag+13500000 && voice_until==start+30000000);
    assert(reply_open(clip));
    unsigned char data[8];
    assert(reply_read(data,sizeof data)==8 && data[0]==1);
    reply_close();

    // Never resume an expired turn, even on a valid last chunk.
    voice_lag=10400000;
    assert(app_link_recognize(pcm,50,&clip)==29 && !clip);
    int previous=synthesis;
    model_lag=13500000;
    assert(app_link_recognize(pcm,50,&clip)==29 && !clip && synthesis==previous);
    cancel_model=true;
    model_lag=1200000;
    assert(app_link_recognize(pcm,50,&clip)==12 && !clip && synthesis==previous);
    cancel_model=false;
    asr_lag=model_lag=voice_lag=0;
    app_link_on_reply_ready(ready);
    app_link_on_turn_active(check_route);
    gap=true;
    assert(app_link_recognize(pcm,50,&clip)==4 && clip==early_id && notices==1);
    gap=false;
    early_id=0;
    notices=0;
}
static void streaming_tests(void)
{
    app_link_on_reply_ready(ready);
    app_link_on_turn_active(check_route);
    int16_t pcm[50]={0};
    unsigned clip=0;
    phrase="怎么了";res=ANSWER;online=true;
    assert(app_link_recognize(pcm,50,&clip)==4 && !early_id && !notices);
    route_live=false;
    assert(app_link_recognize(pcm,50,&clip)==12 && !clip);
    route_live=true;
    mode=SILENT;
    assert(app_link_recognize(pcm,50,&clip)==29 && !clip && !early_id && !notices);
    mode=INTRO;
    assert(app_link_recognize(pcm,50,&clip)==4 && clip==early_id && notices==1);
    unsigned char remainder[800];
    assert(reply_read(remainder,sizeof remainder)==800 && remainder[0]==1);
    reply_close();
    for (mode=NORMAL;mode<=EXPIRE;mode++) {
        early_id=0;
        int previous=notices;
        int result=app_link_recognize(pcm,50,&clip);
        assert(early_id && notices==previous+1);
        unsigned char data[800];
        if (mode==NORMAL || mode==CLOSE_EARLY) {
            assert(result==4 && clip==early_id);
            if (mode==NORMAL) {
                assert(reply_read(data,sizeof data)==800);
                for (unsigned i=0;i<sizeof data;i++) assert(data[i]==2);
                assert(reply_read(data,800)==0);
                reply_close();
            }
            assert(reply_open(clip) && reply_read(data,800)==800 && data[0]==1);
            reply_close();
        } else {
            assert(result==(mode==HOME ? 12 : 29) && !clip);
            assert(reply_read(data,800)==-1);
            if (mode!=REROUTE) reply_close();
            assert(!reply_open(early_id));
        }
    }
}

int main(void)
{
    int16_t pcm[50]={0};
    unsigned clip=0;
    app_link_on_reply_start(reply_started);
    assert(!app_link_recognize(NULL,50,&clip));
    assert(!app_link_recognize(pcm,0,&clip));
    assert(!app_link_recognize(pcm,50,&clip) && setups==1 && !saved);
    assert(app_link_recognize(pcm,50,&clip)==4 && clip>=0x60000000 && setups==2 && saved);
    assert(preparing==1);
    unsigned first=clip;
    assert(!reply_open(first+1) && reply_open(first));
    unsigned char data[16];
    assert(reply_read(data,4)==4 && reply_read(data,12)==4 && reply_read(data,2)==0);
    reply_close();
    assert(reply_open(first));
    phrase="它怎么停下来";
    assert(app_link_recognize(pcm,50,&clip)==4 && clip!=first && setups==2);
    reply_close();
    assert(!reply_open(first) && reply_open(clip));
    reply_close();
    now+=61000000;
    assert(!reply_open(clip));
    phrase="我喜欢蓝色"; assert(app_link_recognize(pcm,50,&clip)==4 && chats==2);
    phrase="我家的地址"; assert(app_link_recognize(pcm,50,&clip)==4 && chats==2);
    phrase="我想看磁悬浮";res=VIDEO;assert(app_link_recognize(pcm,50,&clip)==2 && clip==21);
    phrase="第一个。";assert(app_link_recognize(pcm,50,&clip)==2 && clip==21 && chats==3);
    assert(preparing==4); // Two chat answers, memory and privacy, no media requests.
    now+=31000000;
    res=ANSWER;assert(app_link_recognize(pcm,50,&clip)==4 && chats==4 && !pending);
    phrase="再见";assert(app_link_recognize(pcm,50,&clip)==10 && !clip && chats==4);
    char custom[sizeof VIDEO+32];
    char *topic=strstr(VIDEO,"磁悬浮");
    snprintf(custom,sizeof custom,"%.*s小火车%s",(int)(topic-VIDEO),VIDEO,topic+strlen("磁悬浮"));
    res=custom;phrase="我想看小火车";
    assert(app_link_recognize(pcm,50,&clip)==20 && !clip);
    snprintf(custom,sizeof custom,"%.*s火箭%s",(int)(topic-VIDEO),VIDEO,topic+strlen("磁悬浮"));
    phrase="我想看火箭";
    assert(app_link_recognize(pcm,50,&clip)==20 && !clip);
    int requests=chats;
    phrase="暂停。";assert(app_link_recognize(pcm,50,&clip)==6 && !clip);
    phrase="继续播放";assert(app_link_recognize(pcm,50,&clip)==7 && !clip);
    phrase="下一首";assert(app_link_recognize(pcm,50,&clip)==8 && !clip);
    phrase="上一首";assert(app_link_recognize(pcm,50,&clip)==9 && !clip);
    phrase="再听一遍";assert(app_link_recognize(pcm,50,&clip)==11 && !clip);
    assert(chats==requests);
    phrase="别暂停";res="{}";assert(app_link_recognize(pcm,50,&clip)==29 && !clip);
    phrase="暂停？";assert(app_link_recognize(pcm,50,&clip)==29 && !clip);
    assert(chats==requests+2);
    phrase="测试";res=ANSWER;fail_tts=true;
    assert(app_link_recognize(pcm,50,&clip)==29 && !clip);
    fail_tts=false;cancel=true;
    assert(app_link_recognize(pcm,50,&clip)==12 && !clip);
    cancel=false;phrase=NULL;
    assert(app_link_recognize(pcm,50,&clip)==29 && !clip);
    phrase="";
    assert(app_link_recognize(pcm,50,&clip)==28 && !clip);
    online=false; assert(app_link_recognize(pcm,50,&clip)==0);
    assert(preparing==6 && preparing==synthesis);
    online=true;paired=true;int before=chats;
    size_t original_size=saved;
    saved=0; // Studio owns ASR, chat and TTS; the toy requires no cloud key.
    int calls=direct_calls;
    phrase=NULL;
    assert(app_link_recognize(pcm,50,&clip)==29 && !clip);
    nas_status=ASR_EMPTY;
    assert(app_link_recognize(pcm,50,&clip)==28 && !clip);
    expire_asr=true;
    assert(app_link_recognize(pcm,50,&clip)==28 && !clip);
    expire_asr=false;
    phrase="";
    assert(app_link_recognize(pcm,50,&clip)==28 && !clip);
    nas_status=ASR_FAILED;
    phrase="音量";
    assert(app_link_recognize(pcm,50,&clip)==29 && !clip && direct_calls==calls);
    nas_status=ASR_TEXT;
    cancel_asr=true;
    assert(app_link_recognize(pcm,50,&clip)==12 && !clip && direct_calls==calls);
    cancel_asr=false;
    nas_status=ASR_TEXT;
    assert(app_link_recognize(pcm,50,&clip)==27 && clip==40 && direct_calls==calls);
    ask_agent=true;
    saved=original_size;
    phrase="我喜欢蓝色";assert(app_link_recognize(pcm,50,&clip)==4 && chats==before);
    assert(reply_open(clip) && reply_read(data,8)==8 && !strcmp(subtitle,"蓝色。"));
    reply_close();app_link_end_dialogue();assert(!subtitle[0]);
    assert(direct_calls==calls);
    slow_turn_tests();
    memcpy(storage,"ark",4);paired=false;
    streaming_tests();
    puts("device independence, speech playback, memory, cancellation PASS");
}
