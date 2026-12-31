// SPDX-License-Identifier: Apache-2.0
#include "app_link.h"
#include "link_internal.h"
#include "cJSON.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static const char *response;
static bool live=true, cancel_read;
static int64_t asr_deadline;
static bool valid(void) { return live; }
int64_t esp_timer_get_time(void) { return 120000000; }
void esp_fill_random(void *dst,size_t n) { memset(dst,0x12,n); }
unsigned app_media_volume(void) { return 40; }
int app_media_message_count(void) { return 2; }
bool app_link_online(void) { return true; }
unsigned app_link_items(unsigned kind,unsigned *ids,unsigned limit)
{
    assert(limit && ids);
    ids[0]=kind+100;
    return 1;
}
int link_dialogue_post(dialogue_kind_t kind,const void *body,size_t len,char *out,size_t capacity,
                       int64_t deadline,bool (*active)(void))
{
    if (kind==DIALOGUE_FINAL) {
        assert(len==4 && active());
        asr_deadline=deadline;
        if (cancel_read) live=false;
        if (!response) return -1;
        return snprintf(out,capacity,"%s",response);
    }
    assert(kind==DIALOGUE_AGENT && deadline==121000000 && active() && len==strlen(body));
    cJSON *request=cJSON_Parse(body);
    assert(request && cJSON_GetArraySize(request)==8);
    assert(!strcmp(cJSON_GetObjectItem(request,"session")->valuestring,"121212120000000a"));
    assert(cJSON_GetObjectItem(request,"screen")->valueint==3);
    assert(cJSON_GetObjectItem(request,"current")->valuedouble==2147483649.);
    assert(cJSON_GetObjectItem(request,"volume")->valueint==40);
    assert(cJSON_GetObjectItem(request,"recordings")->valueint==2);
    assert(cJSON_GetObjectItem(request,"uptime")->valueint==120);
    assert(cJSON_IsTrue(cJSON_GetObjectItem(request,"online")));
    cJSON_Delete(request);
    if (!response) return -1;
    return snprintf(out,capacity,"%s",response);
}
static void turn(const char *input,const char *data,int action,unsigned id)
{
    unsigned clip=999;
    char answer[257]="stale";
    response=data;
    assert(agent_turn(input,10,121000000,valid,&clip,answer,sizeof answer)==action);
    assert(clip==id);
    assert(!strcmp(answer,action==0 ? "蓝色。" : ""));
}
#define ACTION(a,c) "{\"action\":" #a ",\"clip\":" #c ",\"answer\":\"\"}"
int main(void)
{
    app_link_set_device_state(3,0x80000001u);
    turn("天空是什么颜色","{\"action\":0,\"clip\":0,\"answer\":\"蓝色。\"}",0,0);
    turn("播放视频",ACTION(2,102),2,102);
    turn("播放视频",ACTION(2,103),29,0);
    turn("打开视频",ACTION(22,0),22,0);
    turn("播放音乐",ACTION(3,103),3,103);
    turn("照片",ACTION(23,123),23,123);
    turn("图片",ACTION(23,103),29,0);
    turn("语音",ACTION(4,104),4,104);
    turn("语音",ACTION(4,2147483649),4,2147483649u);
    turn("语音",ACTION(4,2147483651),29,0);
    turn("语音",ACTION(4,2147483648),29,0);
    turn("音量",ACTION(27,85),27,85);
    turn("音量",ACTION(27,86),29,0);
    turn("音量",ACTION(27,0),29,0);
    turn("打开音乐",ACTION(24,0),24,0);
    turn("下一首",ACTION(8,0),8,0);
    turn("不要录音",ACTION(5,0),29,0);
    turn("我想录一段话",ACTION(5,0),5,0);
    turn("我想录一段语音",ACTION(5,0),5,0);
    turn("异常",ACTION(24,35),29,0);
    turn("异常",ACTION(30,0),29,0);
    turn("异常",ACTION(0,0),29,0);
    turn("异常",ACTION(0,1),29,0);
    turn("异常",ACTION(null,0),29,0);
    turn("异常",ACTION(10,false),29,0);
    turn("异常",ACTION(22.5,0),29,0);
    turn("异常",ACTION(10,-1),29,0);
    turn("异常",ACTION(4,4294967296),29,0);
    turn("异常",ACTION(10,0) "stuff",29,0);
    turn("异常","{}",29,0);
    turn("异常",NULL,29,0);
    int16_t pcm[2]={0};
    char text[32];
    response="{\"text\":\"天空。\"}";
    assert(agent_transcribe(pcm,2,121000000,valid,text,sizeof text) && !strcmp(text,"天空。"));
    assert(!agent_transcribe(pcm,2,121000000,valid,text,2));
    response="{\"text\":\"\"}";
    assert(!agent_transcribe(pcm,2,121000000,valid,text,sizeof text));
    assert(agent_transcribe_result(pcm,2,121000000,valid,text,sizeof text)==ASR_EMPTY && !*text);
    response="{\"text\":\"  \"}";
    assert(agent_transcribe_result(pcm,2,121000000,valid,text,sizeof text)==ASR_EMPTY);
    response=NULL;
    assert(agent_transcribe_result(pcm,2,121000000,valid,text,sizeof text)==ASR_FAILED);
    response="{\"text\":null}";
    assert(agent_transcribe_result(pcm,2,121000000,valid,text,sizeof text)==ASR_FAILED);
    response="{\"text\":\"录音\",\"action\":5}";
    assert(!agent_transcribe(pcm,2,121000000,valid,text,sizeof text));
    const char *bad[]={"{}","[]","not json","{\"text\":[]}","{\"text\":{}}",
        "{\"text\":\"a\\u0000b\"}","{\"text\":\"x\",\"text\":\"\"}"};
    for (size_t i=0;i<sizeof bad/sizeof *bad;i++) {
        response=bad[i];
        assert(agent_transcribe_result(pcm,2,121000000,valid,text,sizeof text)==ASR_FAILED && !*text);
    }
    response="{\"text\":\"好\"}";
    assert(agent_transcribe_result(pcm,2,123000000,valid,text,sizeof text)==ASR_TEXT);
    assert(asr_deadline==123000000);
    assert(agent_transcribe_result(pcm,2,133500000,valid,text,sizeof text)==ASR_TEXT);
    assert(asr_deadline==129000000);
    assert(agent_transcribe_result(pcm,2,121000000,valid,NULL,sizeof text)==ASR_FAILED);
    assert(agent_transcribe_result(pcm,2,121000000,valid,text,0)==ASR_FAILED);
    assert(agent_transcribe_result(NULL,2,121000000,valid,text,sizeof text)==ASR_FAILED);
    assert(agent_transcribe_result(pcm,0,121000000,valid,text,sizeof text)==ASR_FAILED);
    assert(agent_transcribe_result(pcm,80001,121000000,valid,text,sizeof text)==ASR_FAILED);
    assert(agent_transcribe_result(pcm,2,121000000,NULL,text,sizeof text)==ASR_FAILED);
    cancel_read=true;
    assert(agent_transcribe_result(pcm,2,121000000,valid,text,sizeof text)==ASR_FAILED && !*text);
    assert(agent_transcribe_result(pcm,2,121000000,valid,text,sizeof text)==ASR_FAILED);
    turn("取消",ACTION(10,0),29,0);
}
