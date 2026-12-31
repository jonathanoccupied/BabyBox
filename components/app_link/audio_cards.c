// SPDX-License-Identifier: Apache-2.0
// The render task never waits for the network. The existing preview task
// handles a single request at a time and gives priority to active video.
#include "app_link.h"
#include "app_media.h"
#include "voice_cache.h"
#include "media_sync.h"
#include "link_internal.h"
#include "cJSON.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

enum { SLOTS=20, RETRY_US=5000000, LOCAL=0x80000000u, RECORDINGS=1024 };
typedef struct {
    unsigned clip,kind,empty;
    char asset[33];
    int64_t seen,retry;
    bool queued,loading,done,background;
    app_link_audio_t value;
} slot_t;
static struct {
    SemaphoreHandle_t lock;
    slot_t *slots;
    voice_cache_t *cache;
    unsigned warmed;
    bool family;
    atomic_bool ready;
} audio;

void audio_cards_start(void)
{
    audio.lock=xSemaphoreCreateMutex();
    if (!audio.lock) return;
    audio.slots=heap_caps_malloc(SLOTS*sizeof(slot_t),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if (!audio.slots) return;
    memset(audio.slots,0,SLOTS*sizeof(slot_t));
    audio.cache=voice_cache_start();
    atomic_store(&audio.ready,true);
}

static bool flat(const char *data)
{
    if (!data || *data!='{' || strstr(data,"\\u0000")) return false;
    bool quoted=false;
    for (const char *p=data+1;*p;p++) {
        if (quoted && *p=='\\' && p[1]) ++p;
        else if (*p=='"') quoted=!quoted;
        else if (!quoted && (*p=='[' || *p=='{')) return false;
    }
    return !quoted;
}

typedef enum { LEGACY_EMPTY, PENDING, COMPLETE } result_t;
static bool parse_card(const char *data,app_link_audio_t *info,result_t *result)
{
    if (!flat(data)) return false;
    cJSON *obj=cJSON_ParseWithOpts(data,NULL,true);
    const cJSON *duration=cJSON_GetObjectItemCaseSensitive(obj,"ms");
    const char *format=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(obj,"format"));
    const char *peaks=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(obj,"peaks"));
    const char *text=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(obj,"text"));
    static const char hex[]="0123456789abcdef";
    const cJSON *state=cJSON_GetObjectItemCaseSensitive(obj,"done");
    bool ok=cJSON_GetArraySize(obj)==(state ? 5 : 4) && (!state || cJSON_IsBool(state)) &&
        cJSON_IsNumber(duration) &&
        duration->valueint>0 && duration->valueint<=10800000 && duration->valueint==duration->valuedouble &&
        format && *format && strlen(format)<sizeof info->format &&
        strspn(format,"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")==strlen(format) &&
        text && strlen(text)<sizeof info->text && peaks && strlen(peaks)==96 && strspn(peaks,hex)==96;
    if (ok) {
        *result=state ? (cJSON_IsTrue(state) ? COMPLETE : PENDING) : (*text ? COMPLETE : LEGACY_EMPTY);
        info->ms=(unsigned)duration->valueint;
        strcpy(info->format,format);
        strcpy(info->text,*result==COMPLETE ? text : "");
        for (unsigned i=0;i<48;i++) {
            unsigned hi=(unsigned)(strchr(hex,peaks[i*2])-hex);
            unsigned lo=(unsigned)(strchr(hex,peaks[i*2+1])-hex);
            info->peaks[i]=(uint8_t)(hi*16+lo);
        }
    }
    cJSON_Delete(obj);
    return ok;
}

// Called with the short-lived metadata mutex. A loading entry is pinned.
static slot_t *touch(unsigned clip,unsigned kind,const char *asset,int64_t now)
{
    slot_t *old=NULL;
    for (unsigned i=0;i<SLOTS;i++) {
        slot_t *s=&audio.slots[i];
        if (s->clip==clip && !strcmp(s->asset,asset)) return s;
        if (!s->loading && (!old || !s->clip || s->seen<old->seen)) old=s;
    }
    if (!old) return NULL;
    *old=(slot_t){.clip=clip,.kind=kind,.seen=now};
    strcpy(old->asset,asset);
    return old;
}

// Warm only empty slots. A foreground request always wins and a full gallery
// can evict these unused previews before any card the child has viewed.
static void warm_card(unsigned clip,const char *asset)
{
    (void)xSemaphoreTake(audio.lock,portMAX_DELAY);
    for (unsigned i=0;i<SLOTS;i++) {
        if (audio.slots[i].clip) continue;
        slot_t *s=touch(clip,APP_VOICE,asset,0);
        if (s && !s->loading && !s->queued && !s->retry) {
            s->queued=true;
            s->background=true;
        }
        break;
    }
    (void)xSemaphoreGive(audio.lock);
}

void audio_card_sync(bool disk)
{
    if (!atomic_load(&audio.ready) || link_playing()) return;
    if (disk) voice_cache_sync(audio.cache);
    if (!app_link_online()) return;
    if (!audio.family) {
        unsigned ids[4];
        unsigned count=app_link_items(APP_VOICE,ids,4);
        for (unsigned i=0;i<count;i++) {
            char name[145],asset[33];
            if (media_audio_label(ids[i],name,sizeof name,asset)==APP_VOICE) warm_card(ids[i],asset);
        }
        audio.family=count>0;
    }
    int count=app_media_messages_ready() ? app_media_message_count() : 0;
    if (count<=0 || (unsigned)count>RECORDINGS || (unsigned)count==audio.warmed) return;
    bool ready=true;
    for (int i=count-1;i>=0 && i>=count-8;i--) {
        char id[33];
        if (recording_id((unsigned)i,id)) warm_card(LOCAL+1+(unsigned)i,"");
        else ready=false;
    }
    if (ready) audio.warmed=(unsigned)count;
}

bool app_link_audio(unsigned clip,app_link_audio_t *out)
{
    if (!out) return false;
    *out=(app_link_audio_t){0};
    if (!clip || clip==LOCAL || clip>LOCAL+RECORDINGS) return false;
    char asset[33]={0};
    unsigned kind=APP_VOICE;
    bool done=false;
    if (clip>LOCAL) {
        if (app_media_message_info(clip-LOCAL-1,&out->ms,out->peaks)) strcpy(out->format,"WAV");
    } else {
        kind=media_audio_label(clip,out->title,sizeof out->title,asset);
        if (!kind) return false;
    }
    if (atomic_load(&audio.ready) && xSemaphoreTake(audio.lock,0)==pdTRUE) {
        int64_t now=esp_timer_get_time();
        slot_t *slot=touch(clip,kind,asset,now);
        if (slot) {
            slot->seen=now;
            slot->background=false;
            if (!slot->loading && now>=slot->retry) slot->queued=true;
            if (slot->value.ms) {
                memcpy(slot->value.title,out->title,sizeof out->title);
                *out=slot->value;
                done=slot->done;
            }
        }
        (void)xSemaphoreGive(audio.lock);
    }
    memcpy(out->asset,asset,sizeof asset);
    return out->ms && (kind==APP_MUSIC || done);
}

static bool fetch(const slot_t *slot,app_link_audio_t *out,result_t *result)
{
    char path[72],data[768],id[33];
    bool local=slot->clip>LOCAL;
    if (local) {
        if (!recording_id(slot->clip-LOCAL-1,id)) return false;
        snprintf(path,sizeof path,"/recordings/%s/info",id);
    } else {
        strcpy(id,slot->asset);
        snprintf(path,sizeof path,"/audio/%u/%s",slot->clip,id);
    }
    if (slot->kind==APP_VOICE && voice_cache_get(audio.cache,local,id,out)) {
        *result=COMPLETE;
        return true;
    }
    if (!app_link_online()) return false;
    int n=link_card_download(path,data,sizeof data-1);
    if (n<=0 || n>=(int)sizeof data || memchr(data,0,n)) return false;
    data[n]=0;
    if (!parse_card(data,out,result)) return false;
    if (slot->kind==APP_VOICE && *result==COMPLETE) voice_cache_put(audio.cache,local,id,out);
    return true;
}

static bool step(bool background)
{
    if (!atomic_load(&audio.ready) || link_video_busy()) return false;
    (void)xSemaphoreTake(audio.lock,portMAX_DELAY);
    slot_t *slot=NULL;
    bool online=app_link_online();
    for (unsigned i=0;i<SLOTS;i++) {
        slot_t *s=&audio.slots[i];
        if (s->queued && s->background==background && (online || s->kind==APP_VOICE) && (!slot || s->seen>slot->seen)) slot=s;
    }
    if (slot) {
        slot->queued=false;
        slot->loading=true;
    }
    (void)xSemaphoreGive(audio.lock);
    if (!slot) return false;
    app_link_audio_t card={0};
    result_t result=LEGACY_EMPTY;
    bool success=fetch(slot,&card,&result);
    if (slot->kind==APP_MUSIC) card.text[0]=0;
    (void)xSemaphoreTake(audio.lock,portMAX_DELAY);
    slot->loading=false;
    if (success) {
        slot->value=card;
        slot->done=result==COMPLETE;
        if (!card.text[0]) ++slot->empty;
    }
    // Only old Studio responses are ambiguous. For a pending job, back off
    // while the card is visible so a late retry can still deliver its text.
    bool final=slot->kind==APP_MUSIC || result==COMPLETE || (result==LEGACY_EMPTY && slot->empty>=6);
    int delay=slot->empty>=6 ? 60000000 : RETRY_US;
    slot->retry=success && final ? INT64_MAX : esp_timer_get_time()+delay;
    (void)xSemaphoreGive(audio.lock);
    return true;
}

bool audio_card_step(void) { return step(false); }
bool audio_card_warm_step(void) { return !link_playing() && step(true); }
