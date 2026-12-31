// SPDX-License-Identifier: Apache-2.0
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "learning_link.h"
#include "test_learning_sdk.h"
#include "media_store.h"
#include "link_internal.h"

static time_t now;
static time_t fake_time(time_t *out) { (void)out; return now; }
#define time fake_time
#include "../learning_link.c"
#undef time

static bool online, playing, no_memory, io_error, write_error, ack;
static unsigned pair=1, random_value, posts, fetches, saves, failed_saves;
static char previous[128];
static FILE *attempts;
static uint8_t disk[2][524288 + 32], bundle[524288], result[524288];
static size_t used[2], total;
static unsigned revision;
static int rejection;
static size_t available = 8 * 1024 * 1024;
static bool shrink_failed;
static void (*during_post)(void);

bool app_link_online(void) { return online; }
bool link_playing(void) { return playing; }
bool recording_owner_digest(uint8_t digest[32]) { memset(digest,pair,32); return pair!=0; }
size_t heap_caps_get_free_size(unsigned flags)
{
    assert(flags==(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    return available;
}
void *heap_caps_realloc(void *p,size_t n,unsigned flags)
{
    assert(flags==(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    return shrink_failed ? NULL : realloc(p,n);
}
void *heap_caps_malloc(size_t n,unsigned flags)
{
    assert(flags==(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    return no_memory ? NULL : malloc(n);
}
void heap_caps_free(void *p) { free(p); }
void esp_fill_random(void *dst,size_t n)
{
    memset(dst,0,n);
    ++random_value;
    memcpy(dst,&random_value,sizeof random_value);
}
int media_store_learning_load(bool deck,void *dst,size_t cap)
{
    assert(!playing);
    if (io_error) return -2;
    if (!used[deck]) return -1;
    assert(used[deck]<=cap);
    memcpy(dst,disk[deck],used[deck]);
    return (int)used[deck];
}
bool media_store_learning_save(bool deck,const void *src,size_t n)
{
    assert(!playing && n && n<=sizeof disk[deck]);
    if (write_error) { ++failed_saves; return false; }
    ++saves;
    memcpy(disk[deck],src,n);
    used[deck]=n;
    return true;
}
int link_download(const char *path,void *dst,size_t capacity)
{
    assert(!playing && online && !strcmp(path,"/learn/deck"));
    ++fetches;
    if (!total || total>capacity) return -1;
    memcpy(dst,bundle,total);
    return (int)total;
}
int link_upload_learning(const char *body,size_t n)
{
    assert(!playing && online && n==strlen(body) && n<sizeof previous);
    ++posts;
    if (attempts) assert(fprintf(attempts,"%s\n",body)>0);
    strcpy(previous,body);
    if (during_post) {
        void (*hook)(void)=during_post;
        during_post=NULL;
        hook();
    }
    return rejection ? rejection : ack ? 200 : 0;
}

static size_t card(uint8_t *dst,const char *text)
{
    size_t chars=strlen(text)/3;
    memset(dst,0,24);
    strcpy((char *)dst,text);
    dst[16]=(uint8_t)(chars*6);
    dst[20]=0x20;
    dst[21]=0x03; // 800 bytes
    for (size_t i=0;i<chars;i++) memcpy(dst+24+i*6,(uint8_t[]){1,2,0,1,2,3},6);
    memset(dst+24+chars*6,42,800);
    return 24+chars*6+800;
}
static void build(void)
{
    memcpy(bundle,"HZ01\3\0\0\0",8);
    total=8;
    total+=card(bundle+total,"鱼");
    total+=card(bundle+total,"小兔");
    total+=card(bundle+total,"小猫");
}

static void tick(unsigned n)
{
    for (unsigned i=0;i<n;i++) { learning_sync_step(true); now+=2; }
}
static void reboot(void)
{
    free(syncer.outbox);
    free(syncer.deck);
    memset(&syncer,0,sizeof syncer);
    memset(&incoming,0,sizeof incoming);
}
static void arrival(void) { assert(learning_result("鱼",false,false)); }
static void check_inputs(void)
{
    assert(!learning_result(NULL,false,false) && !learning_result("",false,false));
    assert(!learning_result("㐀",true,false));
    assert(!learning_result("鱼山鸟兔水",false,false) && !learning_result("鱼\"",true,false));
    assert(!learning_result("\xe9\x01",true,false) && !learning_result("\xf0\x9f\x90\x9f",true,false));
    assert(!learning_result("\xe5\xb1",false,false) && !learning_result("あ",false,false));
    assert(!learning_deck(result,sizeof result,&revision));
    build();
    assert(valid_deck(bundle,total));
    bundle[8+15]=1;
    assert(valid_deck(bundle,total));
    bundle[8+15]=2;
    assert(!valid_deck(bundle,total));
    bundle[8+15]=0;
    for (size_t n=0;n<total;n++) assert(!valid_deck(bundle,n));
    assert(!valid_deck(bundle,total+1));
    const int bad[]={0,4,5,8,11,24,27,28,30,32,33};
    for (unsigned i=0;i<sizeof bad/sizeof bad[0];i++) {
        bundle[bad[i]]^=255;
        assert(!valid_deck(bundle,total));
        bundle[bad[i]]^=255;
    }
    bundle[8+20]--;
    assert(!valid_deck(bundle,total));
    bundle[8+20]++;
    memcpy(bundle+8+830+836,bundle+8+830,16);
    assert(!valid_deck(bundle,total));
    build();
}

static void test_delivery(void)
{
    // Before mount and before SNTP.
    assert(learning_shutdown_ready(true));
    pair=0;
    assert(learning_result("鱼",true,true));
    assert(!learning_shutdown_ready(true));
    tick(2);
    assert(!saves && !posts);
    pair=1;
    no_memory=true;
    tick(1);
    no_memory=false;
    io_error=true;
    tick(2);
    assert(!saves && !posts);
    io_error=false;
    tick(4);
    assert(saves && !posts && learning_shutdown_ready(true));
    reboot();
    now=1780000000;
    assert(learning_result("小兔",false,true));
    online=true;
    playing=true;
    tick(2);
    assert(!posts && !fetches);
    playing=false;
    tick(1);
    assert(strstr(previous,"\"preview\":true"));
    assert(posts==1 && !fetches && strstr(previous,"\"term\":\"鱼\""));
    assert(strstr(previous,"\"helped\":true") && strstr(previous,"\"at\":0"));
    char retry[128];
    strcpy(retry,previous);
    // Lost acknowledgment, then reboot. Do not lose or regenerate the ID.
    reboot();
    ack=true;
    during_post=arrival;
    tick(1);
    assert(posts==2 && !strcmp(previous,retry) && !during_post);
    tick(1);
    assert(posts==3 && strstr(previous,"\"term\":\"小兔\"") && strstr(previous,"\"at\":1780000000"));
    tick(1);
    assert(strstr(previous,"\"preview\":false"));
    assert(posts==4 && strstr(previous,"\"term\":\"鱼\"") && strstr(previous,"\"helped\":false"));
    tick(5);
    assert(posts==4 && fetches==1);
}

static void test_deck(void)
{
    assert(learning_deck(result,sizeof result,&revision)==total);
    assert(!memcmp(result,bundle,total) && revision);
    assert(!learning_deck(NULL,total,&revision) && !learning_deck(result,total-1,&revision));
    assert(!learning_deck(result,total,NULL));
    assert(!atomic_flag_test_and_set(&gate));
    assert(!learning_deck(result,total,&revision));
    atomic_flag_clear(&gate);
    const unsigned first=revision;
    assert(learning_deck(result,total,&revision)==total && first==revision);
    unsigned written=saves;
    now+=86400;
    tick(4);
    assert(fetches==2 && saves==written && learning_deck(result,total,&revision)==total && first==revision);
    now+=86400;
    bundle[0]=0;
    tick(2);
    assert(fetches==3 && learning_deck(result,total,&revision)==total && result[0]=='H');
    build();
    bundle[total-1]++;
    write_error=true;
    tick(64);
    assert(failed_saves==1);
    write_error=false;
    tick(56);
    assert(fetches==4 && learning_deck(result,total,&revision)==total && revision!=first);
    assert(!memcmp(result,bundle,total));
    online=false;
    reboot();
    available=4 * 1024 * 1024;
    tick(2);
    assert(!learning_deck(result,total,&revision));
    available=8 * 1024 * 1024;
    shrink_failed=true;
    tick(2);
    shrink_failed=false;
    assert(learning_deck(result,total,&revision)==total && !memcmp(result,bundle,total));
    assert(learning_result("小猫",true,false));
    tick(2);
    reboot();
    pair=2;
    tick(2);
    assert(!learning_deck(result,sizeof result,&revision));
    online=true;
    tick(3);
    assert(posts==4 && fetches==5);
    now+=30*60;
    tick(1);
    assert(fetches==6); // Hinted answers can return during this same day.
}
static void test_backpressure(void)
{
    reboot();
    pair=3;
    failed_saves=0;
    online=false;
    write_error=true;
    for (unsigned i=0;i<20;i++) { assert(learning_result("鱼",false,false)); tick(1); }
    assert(failed_saves<=2 && !learning_shutdown_ready(true));
    write_error=false;
    tick(32);
    reboot();
    ack=false;
    online=true;
    unsigned count=posts;
    tick(4);
    assert(posts==count+1);
    ack=true;
    tick(180);
    assert(posts==count+21);
    reboot();
    online=false;
    unsigned accepted=0;
    while (accepted<1024 && learning_result("山",false,false)) accepted++;
    assert(accepted>0 && accepted<1024);
    for (unsigned i=0;i<1024;i++) { tick(1); if (!learning_result("山",true,false)) break; }
    assert(!learning_result("鱼",true,false));
    reboot();
    count=posts;
    online=false;
    ack=true;
    assert(learning_shutdown_ready(false));
    arrival();
    assert(!learning_shutdown_ready(false));
    learning_sync_step(false);
    assert(!learning_shutdown_ready(false) && posts==count);
    online=true;
    learning_sync_step(false);
    assert(posts==count+1 && syncer.dirty && learning_shutdown_ready(false));
    reboot();
}

static void test_quarantine(void)
{
    pair=4;
    online=ack=true;
    assert(sizeof(result_t)==40);
    assert(learning_result("山",false,true));
    assert(learning_result("小猫",true,false));
    assert(learning_result("兔",false,false));
    unsigned start=posts, downloads=fetches;
    rejection=400;
    tick(1);
    assert(posts==start+1 && strstr(previous,"山"));
    reboot();
    rejection=409;
    tick(1);
    assert(posts==start+2 && strstr(previous,"小猫"));
    rejection=0;
    tick(2);
    assert(posts==start+3 && strstr(previous,"兔") && fetches>downloads);
    reboot();
    tick(1);
    assert(syncer.outbox->count==2 && syncer.rejected==2 && posts==start+3);
    assert(learning_shutdown_ready(false));
    assert(syncer.outbox->answers[0].rejection==400 && syncer.outbox->answers[1].rejection==409);
    rejection=400;
    for (unsigned i=0;i<20;i++) {
        assert(learning_result("鸟",false,true));
        tick(1);
    }
    reboot();
    rejection=0;
    arrival();
    tick(2);
    assert(posts==start+24 && syncer.outbox->count==16 && syncer.rejected==16);
    assert(strstr(previous,"鱼"));
    reboot();
}

static void test_retry_and_refresh(void)
{
    pair=5;
    online=true;
    ack=false;
    unsigned uploads=posts, downloads=fetches;
    arrival();
    tick(1);
    assert(posts==uploads+1);
    char original[128];
    strcpy(original,previous);
    tick(2);
    assert(posts==uploads+1 && fetches==downloads+1 && syncer.outbox->count==1);
    assert(learning_deck(result,sizeof result,&revision)==total);
    ack=true;
    tick(15);
    assert(posts==uploads+2 && !strcmp(previous,original) && !syncer.outbox->count);
    assert(fetches==downloads+2);
    reboot();
}

static void test_course(const char *path)
{
    FILE *f=fopen(path,"rb");
    assert(f);
    size_t n=fread(bundle,1,sizeof bundle,f);
    assert(feof(f) && !ferror(f) && !fclose(f));
    assert(n && bundle[8+15]==1 && valid_deck(bundle,n));
}

int main(int argc,char **argv)
{
    assert(argc==3);
    test_course(argv[1]);
    check_inputs();
    attempts=fopen(argv[2],"w");
    assert(attempts);
    test_delivery();
    test_deck();
    assert(!fclose(attempts));
    attempts=NULL;
    test_backpressure();
    test_quarantine();
    test_retry_and_refresh();
    puts("Learning queue, replay, interrupted delivery, deck validation and pairing isolation PASS");
}
