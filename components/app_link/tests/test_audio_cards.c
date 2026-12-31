// SPDX-License-Identifier: Apache-2.0
#include "test_sync.h"
#include "../voice_cache.c"
#include "../audio_cards.c"

static int64_t now;
static unsigned requests;
static bool online=true,busy,missing,invalid,silent,changed,withdrawn,failed_save;
static unsigned owner=1,writes;
static bool warm,playing;
bool link_playing(void){return playing;}
bool app_media_messages_ready(void){return warm;}
int app_media_message_count(void){return warm ? 1 : 0;}
unsigned app_link_items(unsigned kind,unsigned *ids,unsigned cap)
{
    assert(kind==APP_VOICE && cap);
    ids[0]=42;return warm ? 1 : 0;
}
static char keychar='e';
static const char *extra="";
static uint8_t flash[400*1024];
static int stored;
static bool failed_read;
void mock_sync_info(const char *tag,const char *msg,...){(void)tag;(void)msg;}
void heap_caps_free(void *p){free(p);}
bool recording_owner_digest(uint8_t dst[32]){memset(dst,owner,32);return owner!=0;}
int media_store_voice_load(void *buf,size_t cap)
{
    if (failed_read) return -2;
    if (!stored || (size_t)stored>cap) return -1;
    memcpy(buf,flash,stored);return stored;
}
bool media_store_voice_save(const void *buf,size_t n)
{
    assert(n>0 && n<=sizeof flash);
    if (failed_save) return false;
    memcpy(flash,buf,n);stored=(int)n;++writes;return true;
}
static pthread_mutex_t mutex=PTHREAD_MUTEX_INITIALIZER;
SemaphoreHandle_t xSemaphoreCreateMutex(void) {return &mutex;}
int64_t esp_timer_get_time(void){return now;}
void *heap_caps_malloc(size_t n,unsigned caps){assert(caps);return malloc(n);}
bool link_video_busy(void){return busy;}
bool app_link_online(void){return online;}
bool app_media_message_info(unsigned i,unsigned *ms,uint8_t *peaks)
{
    if (i!=0) return false;
    *ms=1500; memset(peaks,26,48);return true;
}
bool recording_id(unsigned i,char id[33])
{
    if (i || missing) return false;
    memset(id,keychar,32);id[32]=0;return true;
}
unsigned media_audio_label(unsigned clip,char *name,size_t cap,char asset[33])
{
    if (withdrawn || !clip || clip>128) return 0;
    snprintf(name,cap,"Song %u",clip);
    snprintf(asset,33,"%032x",clip+(changed ? 200 : 0));
    return (clip==42 || clip>=113) ? APP_VOICE : APP_MUSIC;
}
int link_card_download(const char *path,void *dst,size_t cap)
{
    ++requests;
    assert(!strncmp(path,"/audio/",7) || !strncmp(path,"/recordings/",12));
    if (invalid) return -1;
    char peaks[97];memset(peaks,'e',96);peaks[96]=0;
    return snprintf(dst,cap,"{\"ms\":1500,\"format\":\"WAV\",\"peaks\":\"%s\",\"text\":\"%s\"%s}",peaks,silent ? "" : "你好",extra);
}
static void restart(void)
{
    free(audio.slots);
    free(audio.cache->data);
    free(audio.cache);
    memset(&audio,0,sizeof audio);
    audio_cards_start();
    audio_card_sync(true);
}

static void cache_tests(void)
{
    app_link_audio_t card;
    unsigned before=requests;
    // 42 and the first local message were evicted from the 20 display slots.
    assert(!app_link_audio(42,&card) && audio_card_step());
    assert(app_link_audio(42,&card) && !strcmp(card.text,"你好") && requests==before);
    extra=",\"done\":false";
    assert(!app_link_audio(114,&card) && audio_card_step());
    assert(!app_link_audio(114,&card) && !card.text[0]);
    for (unsigned i=0;i<5;i++) {
        now+=RETRY_US;
        assert(!app_link_audio(114,&card) && audio_card_step());
    }
    extra=",\"done\":true";
    now+=RETRY_US;
    assert(!app_link_audio(114,&card) && !audio_card_step());
    now+=90000000;
    assert(!app_link_audio(114,&card) && audio_card_step());
    assert(app_link_audio(114,&card) && !card.text[0] && card.ms && !audio_card_step());
    extra=",\"done\":1";
    assert(!app_link_audio(115,&card) && audio_card_step());
    assert(!app_link_audio(115,&card) && !card.ms);
    failed_save=true;
    audio_card_sync(true);
    assert(!writes);
    failed_save=false;
    now+=60*RETRY_US;
    audio_card_sync(true);
    audio_card_sync(true);
    assert(writes==1 && stored);
    online=false;
    before=requests;
    restart();
    assert(!app_link_audio(LOCAL+1,&card) && audio_card_step());
    assert(app_link_audio(LOCAL+1,&card) && !strcmp(card.text,"你好") && card.peaks[1]==238);
    assert(!app_link_audio(114,&card) && audio_card_step());
    assert(app_link_audio(114,&card) && card.ms && !card.text[0]);
    assert(!app_link_audio(42,&card) && audio_card_step());
    assert(app_link_audio(42,&card) && !strcmp(card.text,"你好"));
    withdrawn=true;
    assert(!app_link_audio(42,&card) && !card.text[0]);
    withdrawn=false;changed=true;
    assert(!app_link_audio(42,&card) && audio_card_step());
    assert(!app_link_audio(42,&card) && !card.text[0]);
    changed=false;keychar='d';
    restart();
    assert(!app_link_audio(LOCAL+1,&card) && audio_card_step());
    assert(!app_link_audio(LOCAL+1,&card) && !card.text[0]);
    assert(requests==before);
    keychar='e';owner++;
    restart();
    assert(!app_link_audio(LOCAL+1,&card) && audio_card_step());
    assert(!app_link_audio(LOCAL+1,&card) && !card.text[0]);
    assert(requests==before);
    owner--;stored--;
    restart();
    assert(!app_link_audio(42,&card) && audio_card_step());
    assert(!app_link_audio(42,&card) && !card.text[0] && requests==before);
    online=true;silent=false;extra=",\"done\":true";
    now+=RETRY_US;
    assert(!app_link_audio(42,&card) && audio_card_step());
    assert(app_link_audio(42,&card) && !strcmp(card.text,"你好") && requests==before+1);
    // Boot warms the first saved cards in the preview task, never during playback.
    stored=0;
    before=requests;
    warm=playing=true;
    restart();
    assert(!audio_card_step());
    playing=false;
    audio_card_sync(true);
    assert(!audio_card_step());
    playing=true;
    assert(!audio_card_warm_step());
    playing=false;
    while (audio_card_warm_step()) {}
    assert(requests==before+2 && app_link_audio(42,&card) && app_link_audio(LOCAL+1,&card));
    audio_card_sync(true);
    restart();
    while (audio_card_warm_step()) {}
    assert(requests==before+2 && app_link_audio(42,&card) && app_link_audio(LOCAL+1,&card));
    // Grow beyond the display cache. A cold boot merges any early replies
    // available before NAND finished mounting.
    for (unsigned i=1;i<=32;i++) {
        char id[33];snprintf(id,sizeof id,"%032x",i+1000);
        voice_cache_put(audio.cache,true,id,&card);
    }
    audio_card_sync(true);
    assert(audio.cache->used==34 && audio.cache->capacity>=34);
    audio.cache->loaded=false;
    voice_cache_put(audio.cache,true,"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",&card);
    audio_card_sync(true);
    assert(audio.cache->used==35);
    restart();
    assert(voice_cache_get(audio.cache,true,"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",&card));
    assert(!voice_cache_get(audio.cache,false,"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",&card));
    failed_read=true;
    restart();
    unsigned saved=writes;
    strcpy(card.text,"新的文字");
    voice_cache_put(audio.cache,true,"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",&card);
    audio_card_sync(true);
    assert(writes==saved && !audio.cache->loaded);
    failed_read=false;
    now+=60000000;
    audio_card_sync(true);
    restart();
    assert(audio.cache->used==35);
    assert(voice_cache_get(audio.cache,true,"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",&card));
    assert(!strcmp(card.text,"新的文字"));
}

int main(void)
{
    app_link_audio_t card;
    assert(!app_link_audio(0,&card));
    audio_cards_start();
    audio_card_sync(true);
    assert(!app_link_audio(1,NULL));
    assert(!app_link_audio(1,&card) && !strcmp(card.title,"Song 1") && !card.ms && !requests);
    busy=true;assert(!audio_card_step());
    busy=false;
    assert(audio_card_step() && requests==1);
    assert(app_link_audio(1,&card) && card.ms==1500 && card.peaks[47]==238 && !strcmp(card.format,"WAV"));
    assert(!*card.text && !audio_card_step());
    assert(!strcmp(card.asset,"00000000000000000000000000000001"));
    assert(!app_link_audio(42,&card) && audio_card_step());
    assert(app_link_audio(42,&card) && !strcmp(card.text,"你好"));
    missing=true;
    assert(!app_link_audio(0x80000001u,&card) && card.ms==1500 && card.peaks[10]==26);
    assert(audio_card_step() && !audio_card_step());
    now+=20000000;
    missing=false;
    assert(!app_link_audio(0x80000001u,&card) && audio_card_step());
    assert(app_link_audio(0x80000001u,&card) && !strcmp(card.text,"你好"));
    assert(!app_link_audio(0x80000401u,&card) && !app_link_audio(130,&card));
    invalid=true;
    assert(!app_link_audio(2,&card) && audio_card_step() && !audio_card_step());
    online=false;
    assert(!app_link_audio(3,&card) && !audio_card_step());
    invalid=false;online=true;
    for (int i=4;i<110;i++) {
        now+=10000;
        assert(!app_link_audio(i,&card));
        while (audio_card_step()) {}
        assert(app_link_audio(i,&card) && card.ms==1500);
    }
    // A successful no-speech response must not keep the network busy.
    silent=true;
    unsigned before=requests;
    for (int i=0;i<6;i++) {
        now+=RETRY_US;
        assert(!app_link_audio(113,&card) && audio_card_step());
        assert(!app_link_audio(113,&card) && !audio_card_step());
        assert(!card.text[0] && !strcmp(card.title,"Song 113") && card.ms==1500);
    }
    now+=60*RETRY_US;
    assert(!app_link_audio(113,&card) && !audio_card_step() && requests==before+6);
    result_t done=LEGACY_EMPTY;
    assert(!parse_card("{\"ms\":1}",&card,&done));
    assert(!parse_card("[]",&card,&done));
    assert(!parse_card("{\"format\":[[[]]]}",&card,&done));
    assert(!parse_card("{\"text\":\"\\u0000\"}",&card,&done));
    cache_tests();
}
