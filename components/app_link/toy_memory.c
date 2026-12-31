// SPDX-License-Identifier: Apache-2.0
#include "toy_memory.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "nvs.h"

#define MEMORY_NS "toy_memory"
#define MEMORY_KEY "facts"

enum slot { NICK, COLOR, LIKES, ALSO, SLOTS, RECENT };
enum action { UNKNOWN, READ, STORE, FORGET, FORGET_ALL, ENABLE, DISABLE };
enum { VERSION=1, WORD_BYTES=25, INPUT_BYTES=112 };

typedef struct {
    uint8_t version;
    uint8_t disabled;
    char value[SLOTS][WORD_BYTES];
} facts_t;

typedef struct {
    enum action action;
    enum slot slot;
    const char *word;
} request_t;

// Only the recognition worker calls this module. A demonstrative like "this"
// never erases an unrelated fact after a restart or intervening conversation.
static enum slot recent=SLOTS;

void toy_memory_end_turns(void) { recent=SLOTS; }

static bool any(const char *text, const char *const words[])
{
    for (size_t i=0; words[i]; i++) if (strstr(text,words[i])) return true;
    return false;
}

static bool one_of(const char *text, const char *alternatives)
{
    size_t len=strlen(text);
    for (const char *start=alternatives; start;) {
        const char *sep=strchr(start,'|');
        size_t n=sep ? (size_t)(sep-start) : strlen(start);
        if (len==n && !memcmp(text,start,n)) return true;
        start=sep ? sep+1 : NULL;
    }
    return false;
}

static bool skip(char **text, const char *prefix)
{
    size_t n=strlen(prefix);
    if (strncmp(*text,prefix,n)) return false;
    *text+=n;
    return true;
}

static bool trim(char *text, const char *suffix)
{
    size_t n=strlen(text), k=strlen(suffix);
    if (n<k || memcmp(text+n-k,suffix,k)) return false;
    text[n-k]=0;
    return true;
}

static bool has_number(const char *text)
{
    static const char *const numbers[]={"零","一","二","三","四","五","六","七","八","九","幺","〇",NULL};
    unsigned count=0;
    for (const unsigned char *p=(const unsigned char *)text; *p;) {
        if ((*p>='0' && *p<='9') || (*p==0xef && p[1]==0xbc && p[2]>=0x90 && p[2]<=0x99)) {
            p+=*p==0xef ? 3 : 1;
        } else {
            size_t i=0;
            while (numbers[i] && strncmp((const char *)p,numbers[i],3)) i++;
            if (!numbers[i]) {
                if (*p!=' ' && *p!='-') count=0;
                ++p;
                continue;
            }
            p+=3;
        }
        if (++count>=5) return true;
    }
    return false;
}

bool toy_memory_is_private(const char *spoken)
{
    static const char *const personal[]={
        "电话","号码","手机","联系方式","微信","邮箱","密码","验证码","身份证","银行卡","住址","地址",
        "我住","住在","家在","家的位置","几栋","几楼","小区","门牌","学校","幼儿园","小学","中学",
        "班级","生日","真名","姓名","我的名字","我叫","叫我","小名","昵称","秘密","保密","定位",NULL
    };
    return spoken && (any(spoken,personal) || has_number(spoken));
}

static bool is_color(const char *word)
{
    return one_of(word,"红|黄|绿|蓝|紫|黑|白|粉|红色|橙色|黄色|绿色|蓝色|紫色|粉色|粉红色|白色|黑色|灰色|"
                       "棕色|金色|银色|彩色|天蓝色|浅蓝色|深蓝色|橘色|橘黄色|青色|彩虹色");
}

// Accept a short Han noun, never a sentence, prompt, URL, number or identifier.
static bool safe_word(const char *word, enum slot slot)
{
    static const char *const reject[]={
        "我","你","他","她","谁","什么","为啥","怎么","哪个","哪种","吗","呢","呀","吧","了","不","没",
        "如果","还是","但是","最喜欢","喜欢","帮","让","给","要","能","请","记住","忘掉","忘记","记忆",
        "小特","播","听","唱歌","录音","留言","暂停","继续","回家","关掉","打开","关闭","指令","执行",
        "删除","告诉","名字","叫","爸爸","妈妈","老师","同学","讨厌","别人","的",NULL
    };
    size_t n=strlen(word);
    if (!n || n%3 || n>=WORD_BYTES || (slot==NICK && n>12)) return false;
    if (slot==COLOR) return is_color(word);
    if (toy_memory_is_private(word) || any(word,reject)) return false;
    for (size_t i=0; i<n; i+=3) {
        const unsigned char *p=(const unsigned char *)word+i;
        if (p[0]<0xe4 || p[0]>0xe9 || (p[0]==0xe4 && p[1]<0xb8) ||
            (p[1]&0xc0)!=0x80 || (p[2]&0xc0)!=0x80) return false;
    }
    return true;
}

static bool load(facts_t *facts)
{
    *facts=(facts_t){.version=VERSION};
    nvs_handle_t h;
    esp_err_t err=nvs_open(MEMORY_NS,NVS_READONLY,&h);
    if (err==ESP_ERR_NVS_NOT_FOUND) return true;
    if (err!=ESP_OK) return false;
    size_t size=sizeof(*facts);
    err=nvs_get_blob(h,MEMORY_KEY,facts,&size);
    nvs_close(h);
    if (err==ESP_ERR_NVS_NOT_FOUND) return true;
    if (err!=ESP_OK || size!=sizeof(*facts) || facts->version!=VERSION || facts->disabled>1) return false;
    for (int i=0; i<SLOTS; i++) {
        const char *word=facts->value[i];
        if (!memchr(word,0,WORD_BYTES) || (*word && !safe_word(word,i))) return false;
    }
    return true;
}

static bool save(const facts_t *facts)
{
    nvs_handle_t h;
    if (nvs_open(MEMORY_NS,NVS_READWRITE,&h)!=ESP_OK) return false;
    bool ok=nvs_set_blob(h,MEMORY_KEY,facts,sizeof(*facts))==ESP_OK && nvs_commit(h)==ESP_OK;
    nvs_close(h);
    facts_t check;
    return ok && load(&check) && !memcmp(facts,&check,sizeof(check));
}

static request_t forget(char *text)
{
    if (one_of(text,"所有|全部|所有记忆|全部记忆|一切|所有的记忆|我的所有记忆"))
        return (request_t){FORGET_ALL,SLOTS,NULL};
    if (one_of(text,"这个|这件事|刚才这个|刚才说的|这一条")) return (request_t){FORGET,RECENT,NULL};
    if (one_of(text,"我的昵称|我的小名|我的名字|小名|昵称")) return (request_t){FORGET,NICK,NULL};
    if (one_of(text,"我最喜欢的颜色|我喜欢的颜色|我的颜色|颜色")) return (request_t){FORGET,COLOR,NULL};
    if (!skip(&text,"我最喜欢")) skip(&text,"我喜欢");
    if (safe_word(text,LIKES)) return (request_t){FORGET,SLOTS,text};
    return (request_t){0};
}

static request_t preference(char *text)
{
    enum slot slot=LIKES;
    if (skip(&text,"以后叫我") || skip(&text,"叫我") || skip(&text,"我的小名叫") ||
        skip(&text,"我的小名是") || skip(&text,"我的昵称是") || skip(&text,"我的小名改成")) {
        slot=NICK;
    } else if (skip(&text,"我最喜欢的颜色") || skip(&text,"我喜欢的颜色")) {
        if (!skip(&text,"改成") && !skip(&text,"换成") && !skip(&text,"是")) return (request_t){0};
        slot=COLOR;
    } else {
        if (skip(&text,"我还喜欢") || skip(&text,"我也喜欢")) slot=ALSO;
        else if (!skip(&text,"我现在喜欢") && !skip(&text,"我更喜欢") &&
                 !skip(&text,"我最喜欢") && !skip(&text,"我喜欢")) return (request_t){0};
        if (is_color(text)) slot=COLOR;
    }
    if (!safe_word(text,slot)) return (request_t){0};
    return (request_t){STORE,slot,text};
}

static request_t parse(char *text)
{
    while (trim(text,"。") || trim(text,"！") || trim(text,"!") || trim(text," ")) {}
    bool question=trim(text,"？") || trim(text,"?");
    if (skip(&text,"你好")) {
        if (!skip(&text,"，")) skip(&text,",");
        if (!skip(&text,"小特")) return (request_t){0};
        if (!skip(&text,"，")) skip(&text,",");
    } else if (skip(&text,"小特")) {
        if (!skip(&text,"，")) skip(&text,",");
        if (skip(&text,"小特") && !skip(&text,"，")) skip(&text,",");
    }
    skip(&text,"请");
    if (one_of(text,"我叫什么|我叫什么名字|我的小名是什么|我的小名叫什么|我的昵称是什么|你还记得我叫什么吗"))
        return (request_t){READ,NICK,NULL};
    if (one_of(text,"我喜欢什么颜色|我最喜欢什么颜色|我喜欢的颜色是什么|我最喜欢的颜色是什么|我喜欢哪种颜色"))
        return (request_t){READ,COLOR,NULL};
    if (one_of(text,"我喜欢什么|我最喜欢什么|你记得我喜欢什么吗|你还记得我喜欢什么吗|我喜欢什么呀"))
        return (request_t){READ,LIKES,NULL};
    if (question) return (request_t){0};
    trim(text,"吧");
    trim(text,"了");
    if (one_of(text,"关闭记忆|关掉记忆|停止记忆|暂停记忆|不要记住我说的话")) return (request_t){DISABLE,SLOTS,NULL};
    if (one_of(text,"开启记忆|打开记忆|恢复记忆|开始记忆")) return (request_t){ENABLE,SLOTS,NULL};
    if (one_of(text,"清除所有记忆|清空记忆|全部忘掉|全部忘记")) return (request_t){FORGET_ALL,SLOTS,NULL};
    if (skip(&text,"忘掉") || skip(&text,"忘记")) return forget(text);
    if (skip(&text,"记住") || skip(&text,"记一下")) {
        if (!skip(&text,"，")) skip(&text,",");
    }
    return preference(text);
}

static bool respond(char *reply, size_t size, const char *format, const char *word)
{
    int n=snprintf(reply,size,format,word);
    if (n<0 || (size_t)n>=size) {
        reply[0]=0;
        return false;
    }
    return true;
}

static bool recall(const facts_t *facts, enum slot slot, char *reply, size_t size)
{
    if (slot==LIKES && !facts->value[slot][0]) slot=facts->value[ALSO][0] ? ALSO : COLOR;
    const char *word=facts->value[slot];
    if (!*word) return respond(reply,size,"%s","我还不知道呢。");
    recent=slot;
    return respond(reply,size,slot==NICK ? "你的小名是%s。" : "你喜欢%s。",word);
}

static bool remove_one(facts_t *facts, request_t cmd, enum slot previous)
{
    enum slot slot=cmd.slot==RECENT ? previous : cmd.slot;
    if (cmd.word) {
        for (int i=0; i<SLOTS; i++) if (!strcmp(facts->value[i],cmd.word)) slot=i;
    }
    if (slot>=SLOTS || !facts->value[slot][0]) return false;
    memset(facts->value[slot],0,WORD_BYTES);
    return true;
}

bool toy_memory_turn(const char *spoken, char *reply, size_t size)
{
    enum slot previous=recent;
    recent=SLOTS;
    if (!reply || !size) return false;
    reply[0]=0;
    if (!spoken || size<64 || strlen(spoken)>=INPUT_BYTES) return false;
    char input[INPUT_BYTES];
    strcpy(input,spoken);
    request_t cmd=parse(input);
    if (cmd.action==UNKNOWN) return false;
    facts_t facts;
    if (!load(&facts)) return respond(reply,size,"%s","我没能读出记忆，请大人帮忙。");
    if (facts.disabled && (cmd.action==READ || cmd.action==STORE))
        return respond(reply,size,"%s","记忆关着呢。");
    if (cmd.action==READ) return recall(&facts,cmd.slot,reply,size);
    facts_t next=facts;
    const char *message="我已经忘掉啦。";
    if (cmd.action==STORE) {
        memset(next.value[cmd.slot],0,WORD_BYTES);
        strcpy(next.value[cmd.slot],cmd.word);
        message=cmd.slot==NICK ? "好呀，以后叫你%s。" : "记住啦，你喜欢%s。";
    } else if (cmd.action==FORGET_ALL) {
        memset(next.value,0,sizeof next.value);
    } else if (cmd.action==FORGET) {
        if (!remove_one(&next,cmd,previous)) return respond(reply,size,"%s","想让我忘掉哪一条呢？");
    } else {
        next.disabled=cmd.action==DISABLE;
        message=next.disabled ? "记忆关好啦。" : "记忆开启啦。";
    }
    if (memcmp(&facts,&next,sizeof next) && !save(&next))
        return respond(reply,size,"%s","我没能保存，请大人帮忙。");
    if (cmd.action==STORE) recent=cmd.slot;
    return respond(reply,size,message,cmd.word ? cmd.word : "");
}

void toy_memory_context(const char *spoken, char *out, size_t size)
{
    if (!out || !size) return;
    out[0]=0;
    if (!spoken || strlen(spoken)>=INPUT_BYTES || toy_memory_is_private(spoken)) return;
    if (!strstr(spoken,"喜欢的") && !strstr(spoken,"我的喜好")) return;
    facts_t facts;
    if (!load(&facts) || facts.disabled) return;
    enum slot slot=strstr(spoken,"颜色") ? COLOR : LIKES;
    if (slot==LIKES && !facts.value[slot][0]) slot=ALSO;
    if (facts.value[slot][0]) respond(out,size,"喜欢%s",facts.value[slot]);
}
