#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "talk.h"
#include "cJSON.h"
#define ASK(c) "{\"choices\":[{\"finish_reason\":\"stop\",\"message\":{\"role\":\"assistant\",\"content\":\"" c "\"}}]}"
#define TOOL(n,a) "{\"choices\":[{\"finish_reason\":\"tool_calls\",\"message\":{\"role\":\"assistant\",\"tool_calls\":[{\"type\":\"function\",\"function\":{\"name\":\"" n "\",\"arguments\":\"" a "\"}}]}}]}"
#define ACT(a) TOOL("device_control","{\\\"action\\\":\\\"" a "\\\"}")
#define VIDEO TOOL("play_media","{\\\"kind\\\":\\\"video\\\",\\\"query\\\":\\\"磁悬浮\\\"}")
int main(void) {
    talk_result_t r={0};
    char *body=talk_request("我想看磁悬浮","喜欢磁悬浮",1);
    cJSON *root=cJSON_Parse(body);
    assert(root && cJSON_GetArraySize(cJSON_GetObjectItem(root,"tools"))==2);
    assert(strstr(body,"喜欢磁悬浮") && strstr(body,"我想看磁悬浮"));
    cJSON_Delete(root); free(body);
    assert(talk_parse("我想看磁悬浮",VIDEO,&r));
    assert(r.action==2 && !strcmp(r.query,"磁悬浮"));
    talk_remember("我想看磁悬浮","正在找磁悬浮。",3);
    body=talk_request("它为什么会飘起来","",6);
    assert(strstr(body,"我想看磁悬浮") && !strstr(body,"\"tools\""));
    free(body);
    body=talk_request("它怎么停下来","",101);
    assert(!strstr(body,"我想看磁悬浮")); free(body);
    assert(talk_parse("它为什么会飘起来",ASK("磁力让它浮起来。"),&r));
    assert(!r.action && !strcmp(r.answer,"磁力让它浮起来。"));
    assert(!talk_parse("磁悬浮为什么能飘起来",VIDEO,&r));
    assert(!talk_parse("不要看磁悬浮",VIDEO,&r));
    assert(!talk_parse("我要看磁悬浮",TOOL("delete","{}"),&r));
    assert(!talk_parse("我想看磁悬浮",TOOL("play_media","{\\\"kind\\\":\\\"video\\\",\\\"query\\\":\\\"123\\\"}"),&r));
    assert(!talk_parse("录音？",ACT("record"),&r));
    assert(!talk_parse("不听歌",ACT("music"),&r));
    assert(!talk_parse("别暂停",ACT("pause"),&r));
    assert(!talk_parse("你可以录音吗",ACT("record"),&r));
    assert(!talk_parse("给我放录音",ACT("record"),&r));
    assert(talk_parse("我要给妈妈留言。",ACT("record"),&r) && r.action==5);
    assert(talk_parse("停下吧",ACT("pause"),&r) && r.action==6);
    assert(!talk_parse("听听",ACT("upload"),&r));
    assert(!talk_parse("你是谁",ASK("小特，小特"),&r));
    assert(!talk_parse("你是谁",ASK("你好，小特"),&r));
    assert(talk_parse("你是谁",ASK("我是小特。"),&r));
    assert(talk_wants_recording("你好，小特，帮我录音"));
    assert(talk_wants_recording("小特小特，请留言"));
    assert(!talk_wants_recording("小特小特，不要录音"));
    assert(!talk_wants_recording("你好小特，录音？"));
    assert(talk_end("你好小特，再见") && talk_end("小特小特，晚安"));
    assert(talk_transport("小特小特，暂停")==6);
    assert(!talk_parse("你是谁",ASK("告诉我你的家庭住址。"),&r));
    assert(!talk_parse("你是谁",ASK("https://bad"),&r));
    assert(!talk_parse("问","{}",&r));
    assert(!talk_parse("问","not json",&r));
    assert(talk_end("不聊了。") && talk_end("再见") && !talk_end("鲸鱼会唱歌吗"));
    assert(!talk_end("回家？"));
    assert(talk_parse("返回首页",ACT("home"),&r) && r.action==10);
    assert(!talk_parse("小熊住在哪里",ACT("home"),&r));
    assert(talk_transport("暂停。")==6 && talk_transport("继续播放")==7);
    assert(talk_transport("下一首")==8 && talk_transport("上一个")==9);
    assert(talk_transport("再来一遍。")==11);
    assert(!talk_transport("别暂停") && !talk_transport("暂停？") && !talk_transport("如何播放"));
    assert(!talk_transport("我要录音") && !talk_transport(NULL));
    talk_reset();
    puts("device conversation PASS");
}
