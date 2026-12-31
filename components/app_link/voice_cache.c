// SPDX-License-Identifier: Apache-2.0
#include "voice_cache.h"
#include "link_internal.h"
#include "media_store.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <string.h>

enum { MAX_VOICES=1024+256, INITIAL=16, VERSION=1, RETRY_SAVE_US=30000000 };
#define VOICE_RAM (MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)

// Titles come from the current directory. Never persist a pairing key, an
// ordinal, a pending recognition or the text of a live assistant session.
typedef struct {
    uint32_t ms;
    uint8_t local,peaks[48];
    char id[33],format[12],text[193];
} preview_t;
typedef struct {
    uint32_t version;
    uint8_t owner[32];
    preview_t rows[];
} snapshot_t;
#define SIZE_FOR(n) (sizeof(snapshot_t)+(n)*sizeof(preview_t))
_Static_assert(SIZE_FOR(MAX_VOICES)<=400*1024,"voice cache exceeds NAND limit");

struct voice_cache {
    SemaphoreHandle_t lock;
    snapshot_t *data;
    unsigned used,capacity,replace;
    bool loaded,dirty;
    int64_t retry;
};

voice_cache_t *voice_cache_start(void)
{
    voice_cache_t *v=heap_caps_malloc(sizeof *v,VOICE_RAM);
    if (!v) return NULL;
    *v=(voice_cache_t){.capacity=INITIAL,.data=heap_caps_malloc(SIZE_FOR(INITIAL),VOICE_RAM)};
    if (!v->data || !recording_owner_digest(v->data->owner) || !(v->lock=xSemaphoreCreateMutex())) {
        heap_caps_free(v->data);
        heap_caps_free(v);
        return NULL;
    }
    v->data->version=VERSION;
    return v;
}

static preview_t *lookup(voice_cache_t *v,bool local,const char *id)
{
    for (unsigned i=0;i<v->used;i++) {
        preview_t *p=&v->data->rows[i];
        if (p->local==local && !strcmp(p->id,id)) return p;
    }
    return NULL;
}

bool voice_cache_get(voice_cache_t *v,bool local,const char *id,app_link_audio_t *out)
{
    if (!v) return false;
    (void)xSemaphoreTake(v->lock,portMAX_DELAY);
    const preview_t *p=lookup(v,local,id);
    bool found=p!=NULL;
    if (found) {
        out->ms=p->ms;
        memcpy(out->peaks,p->peaks,sizeof p->peaks);
        strcpy(out->format,p->format);
        strcpy(out->text,p->text);
    }
    (void)xSemaphoreGive(v->lock);
    return found;
}

static bool append(voice_cache_t *v,const preview_t *p)
{
    preview_t *match=lookup(v,p->local,p->id);
    if (match) {
        *match=*p;
        return true;
    }
    if (v->used==v->capacity && v->used<MAX_VOICES) {
        unsigned cap=v->capacity*2;
        if (cap>MAX_VOICES) cap=MAX_VOICES;
        snapshot_t *copy=heap_caps_malloc(SIZE_FOR(cap),VOICE_RAM);
        if (!copy) return false;
        memcpy(copy,v->data,SIZE_FOR(v->used));
        heap_caps_free(v->data);
        v->data=copy;
        v->capacity=cap;
    }
    unsigned index=v->used<MAX_VOICES ? v->used++ : v->replace++%MAX_VOICES;
    v->data->rows[index]=*p;
    return true;
}

void voice_cache_put(voice_cache_t *v,bool local,const char *id,const app_link_audio_t *info)
{
    if (!v || strlen(id)!=32) return;
    preview_t row={.local=local,.ms=info->ms};
    strcpy(row.id,id);
    strcpy(row.text,info->text);
    strcpy(row.format,info->format);
    memcpy(row.peaks,info->peaks,sizeof row.peaks);
    (void)xSemaphoreTake(v->lock,portMAX_DELAY);
    if (append(v,&row)) v->dirty=true;
    (void)xSemaphoreGive(v->lock);
}

static unsigned validate(const snapshot_t *data,int n,const uint8_t owner[32])
{
    if (n<(int)SIZE_FOR(1) || (size_t)n>SIZE_FOR(MAX_VOICES) ||
        ((size_t)n-sizeof *data)%sizeof(preview_t) || data->version!=VERSION ||
        memcmp(data->owner,owner,32)) return 0;
    unsigned count=((size_t)n-sizeof *data)/sizeof(preview_t);
    for (unsigned i=0;i<count;i++) {
        const preview_t *p=&data->rows[i];
        if (!p->ms || p->ms>10800000 || p->local>1 || p->id[32] ||
            strspn(p->id,"0123456789abcdef")!=32 || !p->format[0] ||
            !memchr(p->format,0,sizeof p->format) || !memchr(p->text,0,sizeof p->text)) return 0;
    }
    return count;
}

static bool restore(voice_cache_t *v)
{
    snapshot_t *in=heap_caps_malloc(SIZE_FOR(MAX_VOICES),VOICE_RAM);
    if (!in) return false;
    int n=media_store_voice_load(in,SIZE_FOR(MAX_VOICES));
    if (n==-2) {
        // A transient read failure must not turn a full checkpoint into a
        // partial one containing only this boot's newly downloaded cards.
        heap_caps_free(in);
        v->retry=esp_timer_get_time()+RETRY_SAVE_US;
        return false;
    }
    (void)xSemaphoreTake(v->lock,portMAX_DELAY);
    unsigned count=validate(in,n,v->data->owner);
    // Visible cards can finish downloading before NAND finishes mounting.
    // Keep these and merge the validated checkpoint, never a partial file.
    if (count) {
        unsigned cap=count+v->used;
        if (cap>MAX_VOICES) cap=MAX_VOICES;
        if (cap<INITIAL) cap=INITIAL;
        snapshot_t *compact=heap_caps_malloc(SIZE_FOR(cap),VOICE_RAM);
        if (compact) memcpy(compact,in,SIZE_FOR(count));
        snapshot_t *early=v->data;
        unsigned received=v->used;
        v->data=compact ? compact : in;
        v->capacity=compact ? cap : MAX_VOICES;
        v->used=count;
        for (unsigned i=0;i<received;i++) (void)append(v,&early->rows[i]);
        if (!compact) in=NULL;
        heap_caps_free(early);
    }
    (void)xSemaphoreGive(v->lock);
    heap_caps_free(in);
    if (count) ESP_LOGI("xiaote_cards","Restored %u voice previews",count);
    return true;
}

void voice_cache_sync(voice_cache_t *v)
{
    if (!v || esp_timer_get_time()<v->retry) return;
    if (!v->loaded && !(v->loaded=restore(v))) return;
    (void)xSemaphoreTake(v->lock,portMAX_DELAY);
    size_t bytes=SIZE_FOR(v->used);
    unsigned count=v->used;
    snapshot_t *out=v->dirty ? heap_caps_malloc(bytes,VOICE_RAM) : NULL;
    if (out) {
        memcpy(out,v->data,bytes);
        v->dirty=false;
    }
    (void)xSemaphoreGive(v->lock);
    if (!out) return;
    bool saved=media_store_voice_save(out,bytes);
    heap_caps_free(out);
    if (saved) {
        ESP_LOGI("xiaote_cards","Saved %u voice previews",count);
    } else {
        (void)xSemaphoreTake(v->lock,portMAX_DELAY);
        v->dirty=true;
        (void)xSemaphoreGive(v->lock);
        v->retry=esp_timer_get_time()+RETRY_SAVE_US;
        ESP_LOGW("xiaote_cards","Voice checkpoint deferred");
    }
}
