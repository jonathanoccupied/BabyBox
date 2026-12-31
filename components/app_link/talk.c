// SPDX-License-Identifier: Apache-2.0
#include "talk.h"
#include "cJSON.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#define GET cJSON_GetObjectItemCaseSensitive
enum { HISTORY = 3, HISTORY_AGE = 90, MAX_TEXT = 768, MAX_SPOKEN = 48 };
typedef struct { char user[MAX_TEXT+1], reply[256]; } turn_t;
static struct {
    turn_t turns[HISTORY];
    unsigned used;
    int64_t expires;
} chat;

static const char persona[] =
    "你叫小特，陪三岁小朋友说普通话。理解这次的话，历史只用于指代。"
    "问问题或聊天就直接答，用简单准确的一两句，最多35个汉字，纯文字，不用表情和术语。"
    "只在明确要求时讲简短原创故事。不唱歌、不背歌词，不说唤醒词。不编造经历、结果或记忆。"
    "记忆由玩具管理，不声称自己记下或删除了什么。不要问隐私或要求保密。"
    "危险、用药、不舒服时请孩子马上找身边的大人，不教危险做法。"
    "小特可以录和听留言，留言存在本机，联网后备份到配对的家庭工作台。不能代发信息、上网或控制其他设备。";
static const char instructions[] =
    "只有本轮明确想看或想听已有内容，才调用一次 play_media；看用video，歌用music，声音和录音用voice。"
    "根据幼儿的描述推断主题，保留关键特征，去掉视频、的声音等后缀，不要文件名或编号。"
    "之前问了孩子要哪一个时，按补充特征选。没有指定主题或操作设备用 device_control。"
    "听留言选messages。明确要求现在录音才用record。否定不要执行。问原理要直接回答。";
static const char schema[] =
    "[{\"type\":\"function\",\"function\":{\"name\":\"play_media\",\"description\":\"按主题搜索并播放家长开放的内容\","
    "\"parameters\":{\"type\":\"object\",\"properties\":{\"kind\":{\"type\":\"string\",\"enum\":[\"video\",\"music\",\"voice\"]},"
    "\"query\":{\"type\":\"string\"}},\"required\":[\"kind\",\"query\"],\"additionalProperties\":false}}},"
    "{\"type\":\"function\",\"function\":{\"name\":\"device_control\",\"description\":\"本机操作、听留言、录音、无指定主题播放\","
    "\"parameters\":{\"type\":\"object\",\"properties\":{\"action\":{\"type\":\"string\",\"enum\":["
    "\"video\",\"music\",\"messages\",\"record\",\"pause\",\"resume\",\"next\",\"previous\",\"home\",\"repeat\"]}},"
    "\"required\":[\"action\"],\"additionalProperties\":false}}}]";

void talk_reset(void) { memset(&chat,0,sizeof chat); }

void talk_remember(const char *spoken, const char *reply, int64_t now)
{
    if (now>=chat.expires) talk_reset();
    if (strlen(spoken)>MAX_TEXT || strlen(reply)>=sizeof chat.turns[0].reply) return;
    if (chat.used==HISTORY) {
        memmove(chat.turns,chat.turns+1,(HISTORY-1)*sizeof(turn_t));
        chat.used--;
    }
    turn_t *turn=&chat.turns[chat.used++];
    memcpy(turn->user,spoken,strlen(spoken)+1);
    memcpy(turn->reply,reply,strlen(reply)+1);
    chat.expires=now+HISTORY_AGE;
}

static bool append(cJSON *list, const char *role, const char *text)
{
    cJSON *m=cJSON_CreateObject();
    if (m && cJSON_AddStringToObject(m,"role",role) && cJSON_AddStringToObject(m,"content",text)
        && cJSON_AddItemToArray(list,m)) return true;
    cJSON_Delete(m);
    return false;
}

static bool explanation(const char *s)
{
    return strstr(s,"为什么") || strstr(s,"为啥") || strstr(s,"是什么") ||
           strstr(s,"怎么") || strstr(s,"如何") || strstr(s,"可以录音吗");
}

char *talk_request(const char *spoken, const char *preferences, int64_t now)
{
    if (!spoken || !spoken[0] || strlen(spoken)>MAX_TEXT) return NULL;
    if (now>=chat.expires) talk_reset();
    cJSON *body=cJSON_CreateObject();
    char *out=NULL;
    if (!body) return NULL;
    cJSON *thinking=cJSON_AddObjectToObject(body,"thinking");
    cJSON *list=cJSON_AddArrayToObject(body,"messages");
    if (!thinking || !list || !cJSON_AddStringToObject(body,"model","doubao-seed-2-0-mini-260428")
        || !cJSON_AddStringToObject(thinking,"type","disabled")
        || !cJSON_AddNumberToObject(body,"max_tokens",128)
        || !cJSON_AddNumberToObject(body,"temperature",.25) || !append(list,"system",persona)) goto done;
    if (!explanation(spoken)) {
        if (!cJSON_AddRawToObject(body,"tools",schema) || !append(list,"system",instructions)) goto done;
    }
    if (preferences && *preferences && !append(list,"system",preferences)) goto done;
    for (unsigned i=0;i<chat.used;i++) {
        if (!append(list,"user",chat.turns[i].user) || !append(list,"assistant",chat.turns[i].reply)) goto done;
    }
    if (append(list,"user",spoken)) out=cJSON_PrintUnformatted(body);
done:
    cJSON_Delete(body);
    return out;
}

static bool omit(unsigned char c) { return isspace(c) || ispunct(c); }

static void compact(char *out,const char *s,size_t size)
{
    const char *const punctuation[]={"，","。","！","？","、","：","～","…","“","”",NULL};
    size_t n=0;
    while (*s && n+1<size) {
        if (omit((unsigned char)*s)) { s++; continue; }
        int i=0;
        while (punctuation[i] && strncmp(s,punctuation[i],3)) i++;
        if (punctuation[i]) s+=3;
        else out[n++]=*s++;
    }
    out[n]=0;
}

static const char *without_address(const char *words)
{
    const char *const names[]={"你好小特","小特小特","小特",NULL};
    for (int i=0;names[i];i++) {
        size_t n=strlen(names[i]);
        if (!strncmp(words,names[i],n)) return words+n;
    }
    return words;
}

bool talk_end(const char *spoken)
{
    if (!spoken || strchr(spoken,'?') || strstr(spoken,"？")) return false;
    char words[100];
    compact(words,spoken,sizeof words);
    const char *const stop[]={"再见","拜拜","不聊了","别说了","先不聊了","结束对话",
        "回家","回首页","回到首页","返回首页","回主页","回到主页","返回主页","回主界面",
        "请回首页","请返回首页","返回","结束聊天","退出聊天","晚安","不用了","没事了","不想聊了","聊完了",NULL};
    const char *command=without_address(words);
    for (int i=0;stop[i];i++) if (!strcmp(command,stop[i])) return true;
    return false;
}

int talk_transport(const char *spoken)
{
    if (!spoken || strchr(spoken,'?') || strstr(spoken,"？")) return 0;
    char words[64];
    compact(words,spoken,sizeof words);
    static const struct { const char *words; int action; } commands[]={
        {"暂停",6},{"暂停播放",6},{"继续播放",7},{"继续听",7},{"继续看",7},
        {"下一首",8},{"下一个",8},{"上一首",9},{"上一个",9},
        {"再听一遍",11},{"再看一遍",11},{"再来一遍",11}
    };
    const char *command=without_address(words);
    for (size_t i=0;i<sizeof commands/sizeof commands[0];i++)
        if (!strcmp(command,commands[i].words)) return commands[i].action;
    return 0;
}

bool talk_wants_recording(const char *s)
{
    if (strstr(s,"？") || strchr(s,63)) return false;
    char words[128];
    compact(words,s,sizeof words);
    const char *p=without_address(words);
    const char *const prefix[]={"请","帮我","我想要","我要","我想","想","现在","开始","给我","给妈妈",
                                  "给爸爸","给奶奶","给爷爷","给外婆","给外公",NULL};
    for (int i=0;prefix[i];i++) {
        size_t len=strlen(prefix[i]);
        if (!strncmp(p,prefix[i],len)) p+=len;
    }
    const char *const request[]={"留言","留个言","留一句话","录音","录一段音","录一段话","录个音","录一段语音","录制一段语音","录一段留言","录一条留言","录一段声音",NULL};
    for (int i=0;request[i];i++) {
        size_t n=strlen(request[i]);
        if (!strncmp(p,request[i],n) && (!p[n] || !strcmp(p+n,"吧"))) return true;
    }
    return false;
}

static int control(const char *name)
{
    const char *const choices[]={"video","music","messages","record","pause","resume","next","previous","home","repeat"};
    for (int i=0;i<10;i++) if (!strcmp(name,choices[i])) return i+2;
    return 0;
}

static bool query_ok(const char *s)
{
    if (!s || !*s || strlen(s)>192) return false;
    bool has_text=false;
    for (const unsigned char *p=(const unsigned char*)s;*p;p++) {
        if (*p>=128 || isalpha(*p)) has_text=true;
        else if (!isdigit(*p) && *p!=' ' && *p!='-') return false;
    }
    return has_text;
}

static bool tool(const char *spoken, const char *name, cJSON *args, talk_result_t *out)
{
    if (!name || !cJSON_IsObject(args) || explanation(spoken) || strstr(spoken,"不要") ||
        strstr(spoken,"别放") || strstr(spoken,"别播") || strstr(spoken,"不想") ||
        strstr(spoken,"不用") || strstr(spoken,"不听") || strstr(spoken,"别暂停") ||
        strstr(spoken,"不看") || strstr(spoken,"不许") || strstr(spoken,"禁止") || strstr(spoken,"取消")) return false;
    if (!strcmp(name,"device_control") && cJSON_GetArraySize(args)==1) {
        const char *key=cJSON_GetStringValue(GET(args,"action"));
        out->action=key ? control(key) : 0;
        // Do not let an unrelated question turn into a silent exit.
        return out->action && (out->action!=5 || talk_wants_recording(spoken)) &&
               (out->action!=10 || talk_end(spoken));
    }
    if (strcmp(name,"play_media") || cJSON_GetArraySize(args)!=2) return false;
    const char *kind=cJSON_GetStringValue(GET(args,"kind"));
    const char *q=cJSON_GetStringValue(GET(args,"query"));
    if (!kind || !query_ok(q)) return false;
    out->action=!strcmp(kind,"voice") ? 4 : control(kind);
    if (out->action!=2 && out->action!=3 && strcmp(kind,"voice")) return false;
    memcpy(out->query,q,strlen(q)+1);
    return true;
}

static bool speak(const char *s, talk_result_t *out)
{
    if (!s || !*s || strlen(s)>1024 || strpbrk(s,"<>[]{}#*") || strstr(s,"http") ||
        strstr(s,"住址") || strstr(s,"地址") || strstr(s,"号码") || strstr(s,"密码") ||
        strstr(s,"学校在哪") || strstr(s,"不要告诉") || strstr(s,"别告诉")) return false;
    char simple[1025];
    compact(simple,s,sizeof simple);
    if (!simple[0] || strstr(simple,"你好小特") || strstr(simple,"小特小特")) return false;
    size_t n=0,last=0;
    for (unsigned count=0;s[n] && s[n]!='\n' && s[n]!='\r';count++) {
        if (count==MAX_SPOKEN) { n=last; break; }
        size_t start=n++;
        while (((unsigned char)s[n]&0xc0)==0x80) n++;
        if (n>sizeof(out->answer)-1) return false;
        if (!strncmp(s+start,"。",3) || !strncmp(s+start,"！",3) || !strncmp(s+start,"？",3)) last=n;
    }
    if (!n) return false;
    memcpy(out->answer,s,n);
    out->answer[n]=0;
    return true;
}

bool talk_parse(const char *spoken,const char *json,talk_result_t *out)
{
    *out=(talk_result_t){0};
    if (!json || strlen(json)>32768) return false;
    cJSON *root=cJSON_ParseWithOpts(json,NULL,1);
    cJSON *choice=cJSON_GetArrayItem(GET(root,"choices"),0);
    cJSON *message=GET(choice,"message");
    cJSON *calls=GET(message,"tool_calls");
    const char *reason=cJSON_GetStringValue(GET(choice,"finish_reason"));
    const char *role=cJSON_GetStringValue(GET(message,"role"));
    bool valid=false;
    if (!role || strcmp(role,"assistant") || !reason) goto done;
    if (!strcmp(reason,"stop") && (!calls || cJSON_IsNull(calls) ||
        (cJSON_IsArray(calls) && !cJSON_GetArraySize(calls)))) {
        valid=speak(cJSON_GetStringValue(GET(message,"content")),out);
    } else if (!strcmp(reason,"tool_calls") && cJSON_IsArray(calls) && cJSON_GetArraySize(calls)==1) {
        cJSON *call=cJSON_GetArrayItem(calls,0);
        const char *type=cJSON_GetStringValue(GET(call,"type"));
        cJSON *fn=GET(call,"function");
        const char *payload=cJSON_GetStringValue(GET(fn,"arguments"));
        if (!type || strcmp(type,"function") || !payload || strlen(payload)>1024) goto done;
        cJSON *args=cJSON_ParseWithOpts(payload,NULL,1);
        valid=tool(spoken,cJSON_GetStringValue(GET(fn,"name")),args,out);
        cJSON_Delete(args);
    }
done:
    cJSON_Delete(root);
    if (!valid) *out=(talk_result_t){0};
    return valid;
}
