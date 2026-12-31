// SPDX-License-Identifier: Apache-2.0
#include "test_sync.h"
bool app_media_photo(const uint8_t *src,size_t n,uint16_t *out);
#include "../thumbnails.c"

static bool playing,online=true,oom,fail;
static int64_t now;
static unsigned network_reads,reads,version=1;
static pthread_mutex_t mutex=PTHREAD_MUTEX_INITIALIZER;
SemaphoreHandle_t xSemaphoreCreateMutex(void){return &mutex;}
int xTaskCreateWithCaps(void (*fn)(void *),const char *name,int stack,void *arg,unsigned prio,void *out,unsigned caps){
    (void)fn;(void)name;(void)arg;(void)out;
    assert(stack>=8192 && prio==1 && caps);return pdPASS;
}
void mock_sync_info(const char *tag,const char *msg,...){(void)tag;(void)msg;}
int64_t esp_timer_get_time(void){return now;}
void vTaskDelay(unsigned ms){now+=ms*1000;}
size_t heap_caps_get_free_size(unsigned caps){assert(caps);return oom?0:10000000;}
void *heap_caps_malloc(size_t n,unsigned caps){assert(caps);return malloc(n);}
void heap_caps_free(void *p){free(p);}
bool link_playing(void){return playing;}
bool link_video_busy(void){return playing;}
bool audio_card_step(void){return false;}
bool audio_card_warm_step(void){return false;}
void audio_cards_start(void){}
bool app_media_photo(const uint8_t *src,size_t n,uint16_t *out){assert(n);*out=src[0];return !fail;}
void media_photo_seen(unsigned id,const char *asset,const void *src,size_t n){assert(id && asset && src && n);}
bool app_link_audio(unsigned id,app_link_audio_t *out){(void)id;(void)out;return false;}
bool app_link_online(void){return online;}
unsigned app_link_movies(unsigned *ids,unsigned cap){assert(cap>=2);ids[0]=1;ids[1]=2;return 2;}
unsigned media_audio_tile(unsigned clip){ return clip==4 ? APP_MUSIC : clip==6 ? APP_VOICE : 0; }
bool media_thumb_source(unsigned clip,char *asset,size_t cap,void *dst,size_t *bytes,bool *stored){
    if (!clip || clip>100) return false;
    snprintf(asset,cap,"%08u%024u",version,clip);
    *stored=clip==2;
    *bytes=clip==1 && dst ? 1 : 0;
    if (*bytes) *(uint8_t*)dst=(uint8_t)version;
    return true;
}
bool media_store_preview(const char *asset,void *dst,size_t cap,size_t *bytes){
    assert(strlen(asset)==32 && cap>=APP_THUMB_PACKET);
    reads++; *bytes=1; *(uint8_t*)dst=2; return true;
}
size_t link_preview(const char *path,void *dst,size_t cap){
    assert((!strncmp(path,"/thumb/",7) || !strncmp(path,"/sync/",6)) && cap>=APP_THUMB_PACKET);
    network_reads++; *(uint8_t*)dst=3; return 1;
}
bool app_media_thumbnail(const uint8_t *data,size_t n,uint16_t *dst){
    assert(n); *dst=*data; return !fail;
}
int main(void){
    assert(!app_link_thumbnail(1));
    thumbnails_start();
    assert(!app_link_thumbnail(0) && !app_link_thumbnail(101));
    assert(!app_link_thumbnail(1));
    playing=true;
    assert(!thumbnail_step() && !app_link_thumbnail(1));
    playing=false;
    assert(thumbnail_step());
    assert(*app_link_thumbnail(1)==1 && !reads && !network_reads);
    online=false;
    assert(!app_link_thumbnail(2) && thumbnail_step());
    assert(*app_link_thumbnail(2)==2 && reads==1);
    online=true;
    app_link_preload(7);
    assert(!app_link_thumbnail(3) && thumbnail_step());
    assert(*app_link_thumbnail(3)==3 && network_reads==1);
    assert(thumbnail_step() && *app_link_thumbnail(7)==3 && network_reads==2);
    assert(!app_link_thumbnail(4) && thumbnail_step() && *app_link_thumbnail(4)==3);
    online=false;
    assert(!app_link_thumbnail(6) && thumbnail_step());
    const uint16_t *local=app_link_thumbnail(6);
    assert(local && local[0] && local[112*224+112]!=local[0]);
    online=true;
    version=4;
    assert(!app_link_thumbnail(1) && thumbnail_step());
    assert(*app_link_thumbnail(1)==4);
    fail=true;
    assert(!app_link_thumbnail(5) && thumbnail_step());
    assert(!app_link_thumbnail(5) && !thumbnail_step());
    fail=false;
    now+=10000000;
    assert(!app_link_thumbnail(5) && thumbnail_step() && *app_link_thumbnail(5)==3);
    for (unsigned id=10;id<=48;id++){
        assert(!app_link_thumbnail(id));
        assert(thumbnail_step() && *app_link_thumbnail(id)==3);
    }
    assert(!app_link_photo(8) && photo_step() && *app_link_photo(8)==3);
    assert(!app_link_photo(2) && photo_step() && *app_link_photo(2)==2);
    assert(!app_link_photo(1) && photo_step() && *app_link_photo(1)==4);
    assert(!app_link_photo(0));
    oom=true;
    assert(!app_link_thumbnail(59) && thumbnail_step() && !app_link_thumbnail(59));
}
