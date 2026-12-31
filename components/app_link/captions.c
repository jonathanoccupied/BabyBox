// SPDX-License-Identifier: Apache-2.0
// Optional ASR previews. A busy preview worker drops the next cumulative
// prefix. The main recognition path never waits for this worker.
#include "app_link.h"
#include "link_internal.h"
#include "cJSON.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"
#include "mbedtls/platform_util.h"
#include <string.h>

enum {
    MAX_SAMPLES=80000, MAX_TEXT=768, STACK_BYTES=12*1024, PRIORITY=2,
    PREVIEW_US=2400000, LEAD=5, BYTE_RATE=32000, CHARS_PER_SECOND=4,
    PSRAM=MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT
};

// The critical section covers only the short UI snapshot and job metadata.
// Neither the PCM copy nor the request runs while holding it.
static portMUX_TYPE guard=portMUX_INITIALIZER_UNLOCKED;
static struct {
    char text[MAX_TEXT+1];
    size_t length, played;
    unsigned revision;
    bool speaking;
} visible;
static struct {
    TaskHandle_t worker;
    int16_t *pcm;
    size_t bytes;
    unsigned route, generation, ticket;
    bool closed, busy;
} preview;

// Return the length of a complete UTF-8 scalar. Stop before invalid input,
// including a truncated final character or an overlong encoding.
static size_t width(const unsigned char *p)
{
    if (p[0]<0x80) return p[0]!=0;
    if (p[0]<0xc2 || p[0]>0xf4 || (p[1]&0xc0)!=0x80) return 0;
    if (p[0]<0xe0) return 2;
    if ((p[0]==0xe0 && p[1]<0xa0) || (p[0]==0xed && p[1]>=0xa0) ||
        (p[2]&0xc0)!=0x80) return 0;
    if (p[0]<0xf0) return 3;
    if ((p[0]==0xf0 && p[1]<0x90) || (p[0]==0xf4 && p[1]>=0x90) ||
        (p[3]&0xc0)!=0x80) return 0;
    return 4;
}

static size_t prefix(const char *text,size_t limit,size_t *chars)
{
    size_t n=0,count=0;
    while (count<limit && n<MAX_TEXT) {
        size_t step=width((const unsigned char *)text+n);
        if (!step || step>MAX_TEXT-n) break;
        n+=step;
        count++;
    }
    if (chars) *chars=count;
    return n;
}

// Caller owns guard.
static void publish(const char *text,size_t n)
{
    if (n==visible.length && !memcmp(text,visible.text,n)) return;
    memcpy(visible.text,text,n);
    if (n<visible.length) memset(visible.text+n,0,visible.length-n);
    visible.text[n]=0;
    visible.length=n;
    ++visible.revision;
}

unsigned app_link_caption(char *dst,size_t capacity)
{
    portENTER_CRITICAL(&guard);
    unsigned rev=visible.revision;
    if (dst && capacity) {
        size_t n=visible.length<capacity ? visible.length : capacity-1;
        while (n && (visible.text[n]&0xc0)==0x80) --n;
        memcpy(dst,visible.text,n);
        dst[n]=0;
    }
    portEXIT_CRITICAL(&guard);
    return rev;
}

void caption_set(const char *text)
{
    if (!text) text="";
    size_t n=prefix(text,MAX_TEXT,NULL);
    portENTER_CRITICAL(&guard);
    ++preview.generation;
    preview.closed=true;
    visible.speaking=false;
    publish(text,n);
    portEXIT_CRITICAL(&guard);
}

void caption_progress(const char *text,size_t bytes,size_t total,bool complete)
{
    if (!text || !*text) return;
    size_t chars;
    size_t n=prefix(text,MAX_TEXT,&chars);
    // While the stream is still growing, the received length is only a
    // lower bound. Estimate four syllables/s, then use the known duration.
    size_t shown=bytes/(BYTE_RATE/CHARS_PER_SECOND);
    if (complete && total)
        shown=bytes>=total ? chars : (size_t)((uint64_t)bytes*chars/total);
    if (shown+LEAD<chars) n=prefix(text,shown+LEAD,NULL);
    portENTER_CRITICAL(&guard);
    // A cancelled player can finish its current read after the microphone
    // already sent a new prefix. Only that capture may publish until final.
    if (preview.route && !preview.closed) {
        portEXIT_CRITICAL(&guard);
        return;
    }
    // A late duration update may slow the text down. Do not move backwards.
    // A fresh playback starts with the first small prefix again.
    if (!visible.speaking || bytes<visible.played || n>=visible.length ||
        memcmp(visible.text,text,n)) publish(text,n);
    visible.speaking=true;
    visible.played=bytes;
    portEXIT_CRITICAL(&guard);
}

static bool active(void)
{
    portENTER_CRITICAL(&guard);
    bool valid=preview.ticket==preview.generation && !preview.closed;
    portEXIT_CRITICAL(&guard);
    return valid;
}

// The preview endpoint only returns a flat object. Bound cJSON recursion
// before parsing, and reject embedded NULs that would hide a suffix.
static bool flat(const char *data,size_t n)
{
    bool quoted=false;
    for (size_t i=0;i<n;i++) {
        char ch=data[i];
        if (!ch) return false;
        if (quoted && ch=='\\') {
            if (++i>=n || !strncmp(data+i,"u0000",5)) return false;
        } else if (ch=='"') quoted=!quoted;
        else if (!quoted && (ch=='[' || (ch=='{' && i))) return false;
    }
    return !quoted;
}

static void accept_reply(char *data,size_t n,int64_t deadline)
{
    if (data[n] || !flat(data,n)) return;
    cJSON *doc=cJSON_ParseWithOpts(data,NULL,1);
    cJSON *item=cJSON_GetObjectItemCaseSensitive(doc,"text");
    char *text=cJSON_GetStringValue(item);
    if (text && *text && doc->child==item && !item->next) {
        size_t length=prefix(text,MAX_TEXT,NULL);
        if (!text[length] && esp_timer_get_time()<deadline) {
            portENTER_CRITICAL(&guard);
            if (preview.ticket==preview.generation && !preview.closed) publish(text,length);
            portEXIT_CRITICAL(&guard);
        }
    }
    if (text) mbedtls_platform_zeroize(text,strlen(text));
    cJSON_Delete(doc);
}

static void worker(void *arg)
{
    (void)arg;
    for (;;) {
        ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        if (active()) {
            char reply[MAX_TEXT+1]={0};
            int64_t deadline=esp_timer_get_time()+PREVIEW_US;
            int got=link_dialogue_post(DIALOGUE_PREVIEW,preview.pcm,preview.bytes,reply,sizeof reply,deadline,active);
            if (got>0 && got<=MAX_TEXT && active()) accept_reply(reply,(size_t)got,deadline);
            mbedtls_platform_zeroize(reply,sizeof reply);
        }
        mbedtls_platform_zeroize(preview.pcm,preview.bytes);
        portENTER_CRITICAL(&guard);
        preview.busy=false;
        portEXIT_CRITICAL(&guard);
    }
}

void app_link_partial(const int16_t *pcm,size_t count,unsigned route,bool final)
{
    if (!route || (!final && (!pcm || !count || count>MAX_SAMPLES))) return;
    portENTER_CRITICAL(&guard);
    // The speech task increments its route at each change of mic mode.
    if (preview.route!=route && (!preview.route || (int32_t)(route-preview.route)>0)) {
        preview.route=route;
        ++preview.generation;
        preview.closed=false;
        visible.speaking=false;
        if (!final) publish("",0);
    }
    TaskHandle_t target=NULL;
    if (route==preview.route && !preview.closed) {
        if (final) {
            ++preview.generation;
            preview.closed=true; // Keep the last words visible during recognition.
        } else if (preview.worker && !preview.busy) {
            preview.busy=true;
            preview.ticket=preview.generation;
            preview.bytes=count*sizeof(*pcm);
            target=preview.worker;
        }
    }
    portEXIT_CRITICAL(&guard);
    if (!target) return;
    memcpy(preview.pcm,pcm,preview.bytes);
    xTaskNotifyGive(target);
}

void captions_start(void)
{
    if (!link_agent_enabled() || preview.worker) return;
    int16_t *pcm=heap_caps_malloc(MAX_SAMPLES*sizeof(*pcm),PSRAM);
    if (!pcm) {
        ESP_LOGW("xiaote_caption","No preview buffer");
        return;
    }
    TaskHandle_t handle=NULL;
    if (xTaskCreateWithCaps(worker,"captions",STACK_BYTES,NULL,PRIORITY,&handle,PSRAM)!=pdPASS) {
        heap_caps_free(pcm);
        ESP_LOGW("xiaote_caption","No preview worker");
        return;
    }
    portENTER_CRITICAL(&guard);
    preview.pcm=pcm;
    preview.worker=handle;
    portEXIT_CRITICAL(&guard);
}
