// SPDX-License-Identifier: Apache-2.0
#include "app_link.h"
#include "link_internal.h"
#include "captions_sdk.h"
#include <setjmp.h>
#include <stdio.h>

static bool enabled, no_memory, no_task;
static int16_t samples[80000], *slot;
static unsigned notifications, posts, route=5;
static const char *response="{\"text\":\"小特\"}";
static void (*worker)(void *);
static void *worker_arg;
static jmp_buf idle;
static int64_t now=1000000;
static enum { ACCEPT, FINAL, REPLACE, CANCEL, CLEAR, EXPIRE } event;
static size_t expected=80000;

bool link_agent_enabled(void) { return enabled; }
int64_t esp_timer_get_time(void) { return now; }
void *heap_caps_malloc(size_t n,unsigned caps)
{
    assert(!slot && n==sizeof samples && caps==3);
    return slot=no_memory ? NULL : calloc(1,n);
}
void heap_caps_free(void *p) { assert(p==slot); free(p); slot=NULL; }
int xTaskCreateWithCaps(void (*fn)(void *),const char *name,unsigned stack,void *arg,
                        unsigned priority,TaskHandle_t *handle,unsigned caps)
{
    assert(slot && stack>=8192 && name && priority && caps==3 && !worker);
    if (no_task) return 0;
    worker=fn;
    worker_arg=arg;
    *handle=&notifications;
    return pdPASS;
}
int xTaskNotifyGive(TaskHandle_t handle)
{
    assert(handle==&notifications && !notifications);
    return ++notifications;
}
unsigned ulTaskNotifyTake(int all,unsigned delay)
{
    assert(all==pdTRUE && delay==portMAX_DELAY);
    if (notifications) return notifications--;
    longjmp(idle,1);
}

static void drain(void)
{
    assert(worker && notifications);
    if (!setjmp(idle)) worker(worker_arg);
    assert(!notifications);
    for (size_t i=0;i<expected;i++) assert(!slot[i]);
}

static unsigned expect(const char *text)
{
    char buf[1024];
    unsigned revision=app_link_caption(buf,sizeof buf);
    if (strcmp(text,buf)) fprintf(stderr,"Caption %s expected %s\n",buf,text);
    assert(!strcmp(text,buf));
    return revision;
}

int link_dialogue_post(dialogue_kind_t kind,const void *body,size_t len,char *out,size_t capacity,
                       int64_t deadline,bool (*active)(void))
{
    posts++;
    assert(kind==DIALOGUE_PREVIEW && body==slot && len==2*expected && active());
    assert(slot[0]==7 && slot[expected-1]==9);
    assert(deadline>now && deadline-now<=2500000);
    // Schedule cancellation or a new route during the request. A late success
    // from the transport must never leak into the next turn.
    if (event==FINAL) caption_set("我是最终结果");
    if (event==CLEAR) caption_set("");
    if (event==CANCEL) app_link_partial(NULL,0,route,true);
    if (event==REPLACE) app_link_partial(samples,expected,route+=4,false);
    if (event==EXPIRE) now=deadline+1;
    if (event!=ACCEPT && event!=EXPIRE) assert(!active());
    if (!response) return -1;
    return snprintf(out,capacity,"%s",response);
}

static void send(void)
{
    samples[0]=7;
    samples[expected-1]=9;
    app_link_partial(samples,expected,route,false);
    samples[0]=0;
    samples[expected-1]=0;
    app_link_partial(samples,expected,route,false); // Drop while the slot is owned.
    drain();
}

static void snapshots(void)
{
    caption_set("小特你好");
    unsigned rev=expect("小特你好");
    caption_set("小特你好");
    assert(rev==expect("小特你好"));
    assert(rev==app_link_caption(NULL,0));
    char tiny[6]="x";
    assert(rev==app_link_caption(tiny,0) && !strcmp(tiny,"x"));
    assert(rev==app_link_caption(tiny,sizeof tiny) && !strcmp(tiny,"小"));
    caption_set("A🐻B");
    app_link_caption(tiny,5);
    assert(!strcmp(tiny,"A"));
    app_link_caption(tiny,6);
    assert(!strcmp(tiny,"A🐻"));
    caption_set("小\xe4\xb8");
    expect("小");
    const char *broken[]={"\x80","\xc1\xbf","\xc2","\xe0\x80\x80","\xed\xa0\x80",
                          "\xf0\x80\x80\x80","\xf4\x90\x80\x80","\xf5","\xf0\x9f\x90"};
    for (size_t i=0;i<sizeof broken/sizeof *broken;i++) {
        caption_set(broken[i]);
        expect("");
    }
    caption_set("温度：25°C");
    expect("温度：25°C");
    char limit[775];
    memset(limit,'a',767);
    memcpy(limit+767,"小熊",7);
    caption_set(limit);
    limit[767]=0;
    expect(limit);
    limit[767]='b'; limit[768]='x'; limit[769]=0;
    caption_set(limit);
    limit[768]=0;
    expect(limit);
    caption_set(NULL);
    expect("");
}

static void progress(void)
{
    const char *speech="小特🐻今天讲一个很有意思的故事，好不好呢？";
    size_t prev=0;
    for (size_t bytes=0;bytes<=128000;bytes+=8000) {
        bool complete=bytes>=88000;
        caption_progress(speech,bytes,complete ? 128000 : bytes,complete);
        char buf[200];
        app_link_caption(buf,sizeof buf);
        size_t n=strlen(buf);
        assert(n && n>=prev && !strncmp(buf,speech,n));
        assert((speech[n]&0xc0)!=0x80);
        if (bytes==0) assert(n<strlen(speech));
        if (bytes==32000) assert(n>prev && n<strlen(speech));
        prev=n;
    }
    expect(speech);
    caption_progress(speech,0,0,false);
    char buf[200];
    app_link_caption(buf,sizeof buf);
    assert(strlen(buf)<strlen(speech));
    caption_progress(speech,32000,32000,false);
    unsigned rev=app_link_caption(buf,sizeof buf);
    caption_progress(speech,33000,640000,true); // Slow delivery must not rewind the text.
    assert(rev==expect(buf));
    caption_progress(speech,640000,640000,true);
    expect(speech);
    caption_progress("",0,0,false);
    caption_progress(NULL,0,0,true);
    expect(speech);
    caption_progress("你好",100,100,true);
    expect("你好");
}

static void *publish_alternately(void *unused)
{
    (void)unused;
    for (unsigned i=0;i<20000;i++) caption_set(i%2 ? "小熊，小熊。" : "你好");
    return NULL;
}

static void readers(void)
{
    caption_set("你好");
    pthread_t writer;
    assert(!pthread_create(&writer,NULL,publish_alternately,NULL));
    for (unsigned i=0;i<20000;i++) {
        char buf[32];
        app_link_caption(buf,sizeof buf);
        assert(!strcmp(buf,"你好") || !strcmp(buf,"小熊，小熊。"));
    }
    assert(!pthread_join(writer,NULL));
}

int main(void)
{
    snapshots();
    progress();
    readers();
    captions_start();
    assert(!slot);
    enabled=true;
    no_memory=true; captions_start(); assert(!slot);
    no_memory=false; no_task=true; captions_start(); assert(!slot);
    no_task=false; captions_start(); captions_start();
    app_link_partial(samples,1,0,false);
    app_link_partial(samples,80001,route,false);
    app_link_partial(NULL,2,route,false);
    app_link_partial(samples,0,route,false);
    assert(!notifications);
    send();
    assert(posts==1);
    unsigned rev=expect("小特");
    app_link_partial(NULL,0,route-4,true);
    expected=10500;
    const char *invalid[]={NULL,"", "{}", "[]","{\"text\":42}", "{\"text\":\"a\",\"text\":\"b\"}",
                           "{\"a\":1,\"text\":\"b\"}", "{\"text\":\"bad\\", "{\"text\":\"bad",
                           "{\"text\":{}}", "{\"text\":\"\x80\"}", "{\"text\":[[]]}",
                           "{\"text\":\"a\\u0000b\"}", "{\"text\":\"a\"}x", "{\"text\":\"\"}"};
    for (size_t i=0;i<sizeof invalid/sizeof *invalid;i++) {
        response=invalid[i];
        send();
        assert(rev==expect("小特"));
    }
    char too_big[770];
    memset(too_big,'x',sizeof too_big-1); too_big[sizeof too_big-1]=0;
    response=too_big; send(); assert(rev==expect("小特"));
    response="{\"text\":\"[哪里]，\\\"小熊\\\"？\"}";
    send(); rev=expect("[哪里]，\"小熊\"？");
    response="{\"text\":\"天空为什么是蓝色的？\"}";
    event=EXPIRE; send(); assert(rev==expect("[哪里]，\"小熊\"？"));
    event=ACCEPT; send(); expect("天空为什么是蓝色的？");
    event=FINAL; send(); expect("我是最终结果");
    app_link_partial(samples,expected,route,false); assert(!notifications);
    route+=4; event=CANCEL; send(); expect("");
    route+=4; event=REPLACE; send(); expect("");
    event=ACCEPT; send(); expect("天空为什么是蓝色的？");
    event=CLEAR; send(); expect("");
    route+=4; app_link_partial(samples,expected,route,false);
    unsigned before=posts;
    app_link_partial(NULL,0,route,true);
    drain();
    assert(posts==before);
    app_link_partial(NULL,0,route+4,true); // Quiet turn with no preview.
    route+=8;
    event=ACCEPT; send(); expect("天空为什么是蓝色的？");
    caption_progress("过期的回答",32000,64000,true);
    expect("天空为什么是蓝色的？");
    free(slot);
    puts("Caption snapshots, preview cancellation and spoken progress PASS");
}
