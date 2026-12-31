// SPDX-License-Identifier: Apache-2.0
#include "app_link.h"
#include "app_media.h"
#include "app_audio_art.h"
_Static_assert((int)ART_SIDE==(int)APP_THUMB_WIDTH && (int)ART_SIDE==(int)APP_THUMB_HEIGHT,"tile dimensions");
#include "link_internal.h"
#include "media_sync.h"
#include "media_store.h"
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"
#include "freertos/semphr.h"

enum { SLOTS=12, ASSET=33, STACK=12288, PREWARM=4, RETRY_US=3000000,
       PIXEL_BYTES=APP_THUMB_WIDTH*APP_THUMB_HEIGHT*sizeof(uint16_t),
       WORKSPACE=APP_THUMB_PACKET+APP_THUMB_PACKET+480*480*2+1024*1024 };
#define PSRAM (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
typedef enum { EMPTY, REQUEST, BUSY, READY, FAILED } state_t;
typedef struct {
    unsigned id;
    char asset[ASSET];
    state_t state;
    bool visible;
    uint16_t *pixels;
    int64_t age;
} thumb_t;

// One render consumer pins a ready slot. One producer owns the selected busy
// slot until publication. The mutex covers metadata only, never I/O or decode.
static struct {
    SemaphoreHandle_t lock;
    thumb_t slots[SLOTS], *borrowed;
    atomic_bool ready;
} pool;

static const uint16_t *request(unsigned clip,bool borrow)
{
    char asset[ASSET];
    size_t n=0;
    bool stored=false;
    if (!atomic_load(&pool.ready) || !media_thumb_source(clip,asset,sizeof asset,NULL,&n,&stored))
        return NULL;
    if (xSemaphoreTake(pool.lock,0)!=pdTRUE) return NULL;
    if (borrow) pool.borrowed=NULL;
    const int64_t now=esp_timer_get_time();
    thumb_t *oldest=NULL;
    const uint16_t *result=NULL;
    for (size_t i=0;i<SLOTS;i++) {
        thumb_t *s=&pool.slots[i];
        if (s->id==clip && !strcmp(s->asset,asset)) {
            if (borrow) s->visible=true;
            if (s->state==READY) {
                if (borrow) pool.borrowed=s;
                result=s->pixels;
                if (borrow) s->age=now;
            } else if (s->state==FAILED && now-s->age>=RETRY_US) {
                s->state=REQUEST;
                s->age=now;
            }
            oldest=NULL;
            break;
        }
        if (s==pool.borrowed || s->state==BUSY) continue;
        if (!borrow && s->visible && s->state==REQUEST) continue;
        if (!oldest || (oldest->state!=EMPTY && (s->state==EMPTY || s->age<oldest->age)))
            oldest=s;
    }
    if (oldest) {
        *oldest=(thumb_t){.id=clip,.visible=borrow,.state=REQUEST,.age=now,.pixels=oldest->pixels};
        memcpy(oldest->asset,asset,ASSET);
    }
    (void)xSemaphoreGive(pool.lock);
    return result;
}

const uint16_t *app_link_thumbnail(unsigned clip)
{
    return request(clip,true);
}

void app_link_preload(unsigned clip)
{
    (void)request(clip,false);
}

static size_t fetch(const char *type,unsigned clip,const char *asset,uint8_t *dst)
{
    if (link_video_busy() || !app_link_online()) return 0;
    char path[64];
    int len=snprintf(path,sizeof path,"/%s/%u/%s",type,clip,asset);
    return len>0 && len<(int)sizeof path ? link_preview(path,dst,APP_THUMB_PACKET) : 0;
}

static bool load(thumb_t *slot,uint8_t *data,uint16_t *pixels)
{
    char asset[ASSET];
    unsigned audio=media_audio_tile(slot->id);
    size_t n=audio ? 0 : APP_THUMB_PACKET;
    bool stored=false;
    if (!media_thumb_source(slot->id,asset,sizeof asset,data,&n,&stored) ||
        strcmp(asset,slot->asset) || link_video_busy()) return false;
    // An older audio package contains a black JPEG. Never present a
    // black grid or download audio just to draw the fallback.
    if (audio) {
        size_t cover=fetch("thumb",slot->id,asset,data);
        if (link_video_busy()) return false;
        if (cover && app_media_thumbnail(data,cover,pixels)) return true;
        app_audio_art(pixels,slot->id,audio==APP_VOICE);
        return true;
    }
    if (!n && stored) {
        if (!media_store_preview(asset,data,APP_THUMB_PACKET,&n)) n=0;
    }
    if (!n) n=fetch("thumb",slot->id,asset,data);
    if (!n) n=fetch("sync",slot->id,asset,data); // compatible with the original studio
    return n && !link_video_busy() && app_media_thumbnail(data,n,pixels);
}

// One desired still and one published frame. The render task releases the
// previous frame by requesting another clip, even if its read is still pending.
static struct {
    unsigned wanted,loaded;
    char version[ASSET];
    uint16_t *pixels;
    int64_t retry;
} photo;

const uint16_t *app_link_photo(unsigned clip)
{
    if (!atomic_load(&pool.ready)) return NULL;
    size_t n=0;
    bool stored=false;
    char asset[ASSET];
    if (!clip || !media_thumb_source(clip,asset,sizeof asset,NULL,&n,&stored) ||
        xSemaphoreTake(pool.lock,0)!=pdTRUE) return NULL;
    if (photo.wanted!=clip || strcmp(asset,photo.version)) {
        photo.wanted=clip;
        photo.loaded=0;
        photo.retry=0;
        memcpy(photo.version,asset,ASSET);
    }
    const uint16_t *pixels=photo.loaded==clip ? photo.pixels : NULL;
    (void)xSemaphoreGive(pool.lock);
    return pixels;
}

static bool still(unsigned id,const char *version,uint8_t *data,uint16_t *pixels)
{
    char asset[ASSET];
    size_t n=APP_THUMB_PACKET;
    bool stored=false;
    if (!media_thumb_source(id,asset,sizeof asset,data,&n,&stored) ||
        strcmp(asset,version) || link_video_busy()) return false;
    if (!n && stored && !media_store_preview(asset,data,APP_THUMB_PACKET,&n)) n=0;
    if (!n) n=fetch("sync",id,asset,data);
    if (!n || link_video_busy() || !app_media_photo(data,n,pixels)) return false;
    media_photo_seen(id,asset,data,n);
    return true;
}

static bool photo_step(void)
{
    if (link_video_busy()) return false;
    (void)xSemaphoreTake(pool.lock,portMAX_DELAY);
    unsigned id=photo.wanted;
    char version[ASSET];
    memcpy(version,photo.version,ASSET);
    bool needed=id && !photo.loaded && esp_timer_get_time()>=photo.retry;
    (void)xSemaphoreGive(pool.lock);
    if (!needed) return false;
    uint8_t *data=heap_caps_get_free_size(PSRAM)>WORKSPACE ?
                  heap_caps_malloc(APP_THUMB_PACKET,PSRAM) : NULL;
    if (data && !photo.pixels) photo.pixels=heap_caps_malloc(480*480*sizeof(uint16_t),PSRAM);
    bool ok=data && photo.pixels && still(id,version,data,photo.pixels);
    heap_caps_free(data);
    (void)xSemaphoreTake(pool.lock,portMAX_DELAY);
    if (id==photo.wanted && !strcmp(version,photo.version)) {
        if (ok) photo.loaded=id;
        else photo.retry=esp_timer_get_time()+RETRY_US;
    }
    (void)xSemaphoreGive(pool.lock);
    return true;
}

static bool thumbnail_step(void)
{
    if (link_video_busy()) return false;
    (void)xSemaphoreTake(pool.lock,portMAX_DELAY);
    thumb_t *slot=NULL;
    for (size_t i=0;i<SLOTS;i++) {
        if (pool.slots[i].state!=REQUEST) continue;
        thumb_t *next=&pool.slots[i];
        if (!slot || (next->visible && !slot->visible) ||
            (next->visible==slot->visible && next->age>slot->age)) slot=next;
    }
    if (slot) slot->state=BUSY;
    (void)xSemaphoreGive(pool.lock);
    if (!slot) return false;
    uint8_t *data=heap_caps_get_free_size(PSRAM)>WORKSPACE ?
                  heap_caps_malloc(APP_THUMB_PACKET,PSRAM) : NULL;
    uint16_t *pixels=slot->pixels;
    if (data && !pixels) pixels=heap_caps_malloc(PIXEL_BYTES,PSRAM);
    bool ok=data && pixels && load(slot,data,pixels);
    heap_caps_free(data);
    (void)xSemaphoreTake(pool.lock,portMAX_DELAY);
    slot->pixels=pixels;
    slot->age=esp_timer_get_time();
    slot->state=ok ? READY : link_video_busy() ? REQUEST : FAILED;
    (void)xSemaphoreGive(pool.lock);
    return true;
}

static void worker(void *unused)
{
    (void)unused;
    bool warm=false;
    for (;;) {
        if (!warm && !link_video_busy()) {
            unsigned ids[PREWARM];
            unsigned n=app_link_movies(ids,PREWARM);
            for (unsigned i=0;i<n;i++) (void)request(ids[i],false);
            warm=n!=0;
        }
        bool busy=photo_step() || audio_card_step() || thumbnail_step() || audio_card_warm_step();
        TickType_t delay=pdMS_TO_TICKS(busy ? 5 : 40);
        vTaskDelay(delay ? delay : 1);
    }
}

void thumbnails_start(void)
{
    audio_cards_start();
    pool.lock=xSemaphoreCreateMutex();
    if (!pool.lock) return;
    atomic_store(&pool.ready,true);
    if (xTaskCreateWithCaps(worker,"previews",STACK,NULL,1,NULL,PSRAM)!=pdPASS) {
        atomic_store(&pool.ready,false);
        ESP_LOGW("xiaote_sync","Cannot start previews");
    }
}
