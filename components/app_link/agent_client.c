// SPDX-License-Identifier: Apache-2.0
// Only final ASR transcripts cross the Agent boundary. Never trust a tool result
// to address arbitrary files, transient TTS buffers, or unlisted recordings.
#include "app_link.h"
#include "app_media.h"
#include "link_internal.h"
#include "media_catalog.h"
#include "talk.h"
#include "cJSON.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "mbedtls/platform_util.h"
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { UNAVAILABLE=29, FINAL_ASR_US=6000000 };
static atomic_uint screen_id, current_id, generation;

void app_link_set_device_state(unsigned screen,unsigned clip)
{
    atomic_fetch_add(&generation,1);
    atomic_store(&screen_id,screen<=7 ? screen : 0);
    atomic_store(&current_id,clip);
    atomic_fetch_add(&generation,1);
}

static char *request(const char *text,unsigned session)
{
    static unsigned nonce;
    if (!nonce) esp_fill_random(&nonce,sizeof nonce);
    char key[17];
    snprintf(key,sizeof key,"%08x%08x",nonce,session);
    unsigned version=atomic_load(&generation);
    unsigned screen=atomic_load(&screen_id),clip=atomic_load(&current_id);
    if ((version&1) || version!=atomic_load(&generation)) return NULL;
    int recordings=app_media_message_count();
    cJSON *obj=cJSON_CreateObject();
    bool ok=obj && cJSON_AddStringToObject(obj,"text",text) &&
        cJSON_AddStringToObject(obj,"session",key) && cJSON_AddNumberToObject(obj,"screen",screen) &&
        cJSON_AddNumberToObject(obj,"current",clip) &&
        cJSON_AddNumberToObject(obj,"uptime",esp_timer_get_time()/1000000) &&
        cJSON_AddNumberToObject(obj,"recordings",recordings<0 ? 0 : recordings) &&
        cJSON_AddNumberToObject(obj,"volume",app_media_volume()) &&
        cJSON_AddBoolToObject(obj,"online",app_link_online());
    char *body=ok ? cJSON_PrintUnformatted(obj) : NULL;
    cJSON_Delete(obj);
    return body;
}

static bool permitted(unsigned action,unsigned id,const char *text)
{
    if (action==27) return id && id<=85;
    if (action==4 && id>=0x80000000u) {
        int count=app_media_message_count();
        return count>0 && id>0x80000000u && id-0x80000000u<=(unsigned)count;
    }
    if (action==2 || action==3 || action==4 || action==23) {
        unsigned items[ENTRY_LIMIT];
        unsigned count=app_link_items(action,items,ENTRY_LIMIT);
        for (unsigned i=0;i<count;i++) if (items[i]==id) return true;
        return false;
    }
    if (id) return false;
    if (action==5) return talk_wants_recording(text);
    return (action>=6 && action<=11) || action==22 || (action>=24 && action<=26);
}

static bool number(const cJSON *value,unsigned *target)
{
    if (!cJSON_IsNumber(value) || !(value->valuedouble>=0 && value->valuedouble<=UINT32_MAX))
        return false;
    *target=(unsigned)value->valuedouble;
    return *target==value->valuedouble;
}

static int decode(cJSON *obj,const char *text,unsigned *clip,char *answer,size_t cap)
{
    unsigned action,id;
    const cJSON *reply=cJSON_GetObjectItemCaseSensitive(obj,"answer");
    if (!cJSON_IsObject(obj) || cJSON_GetArraySize(obj)!=3 || !cJSON_IsString(reply) ||
        !number(cJSON_GetObjectItemCaseSensitive(obj,"action"),&action) ||
        !number(cJSON_GetObjectItemCaseSensitive(obj,"clip"),&id)) return UNAVAILABLE;
    const char *s=reply->valuestring;
    if (action) {
        if (*s || !permitted(action,id,text)) return UNAVAILABLE;
        *clip=id;
        return (int)action;
    }
    if (id || !*s || strlen(s)>=cap) return UNAVAILABLE;
    unsigned chars=0;
    for (const unsigned char *p=(const unsigned char *)s;*p;p++) {
        if (*p<32 || ((*p&0xc0)!=0x80 && ++chars>60)) return UNAVAILABLE;
    }
    strcpy(answer,s);
    return 0;
}

// These two paired endpoints have flat responses. Bound recursion before
// entering cJSON on the voice worker's small stack.
static cJSON *parse_flat(char *result,int n,size_t capacity)
{
    if (n<=0 || (size_t)n>=capacity || result[n] || result[0]!='{' || memchr(result,0,n) ||
        strstr(result,"\\u0000")) return NULL;
    bool quoted=false;
    for (int i=1;i<n;i++) {
        char c=result[i];
        if (quoted && c=='\\') ++i;
        else if (c=='"') quoted=!quoted;
        else if (!quoted && (c=='[' || c=='{')) return NULL;
    }
    return cJSON_ParseWithOpts(result,NULL,true);
}

// Transcribe the complete, trimmed utterance over the LAN. A preview is never
// promoted to a final result. Leave 500 ms beyond Studio's local decoder
// window for the TLS handshake and response, bounded by the original turn.
asr_result_t agent_transcribe_result(const int16_t *pcm,size_t count,int64_t end,
                                     bool (*active)(void),char *dst,size_t capacity)
{
    if (!dst || !capacity) return ASR_FAILED;
    *dst=0;
    if (!pcm || !count || count>80000 || !active || !active()) return ASR_FAILED;
    int64_t limit=esp_timer_get_time()+FINAL_ASR_US;
    if (limit>end) limit=end;
    char result[1024];
    int n=link_dialogue_post(DIALOGUE_FINAL,pcm,count*sizeof(*pcm),result,sizeof result,limit,active);
    cJSON *obj=parse_flat(result,n,sizeof result);
    char *s=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(obj,"text"));
    asr_result_t status=cJSON_GetArraySize(obj)==1 && active()
                       ? asr_copy_text(s,dst,capacity) : ASR_FAILED;
    if (s) mbedtls_platform_zeroize(s,strlen(s));
    cJSON_Delete(obj);
    mbedtls_platform_zeroize(result,sizeof result);
    return status;
}

bool agent_transcribe(const int16_t *pcm,size_t count,int64_t end,bool (*active)(void),
                      char *dst,size_t capacity)
{
    return agent_transcribe_result(pcm,count,end,active,dst,capacity)==ASR_TEXT;
}

int agent_turn(const char *text,unsigned session,int64_t deadline,bool (*active)(void),
               unsigned *clip,char *answer,size_t cap)
{
    *clip=0;
    *answer=0;
    if (!active()) return UNAVAILABLE;
    char *body=request(text,session);
    if (!body) return UNAVAILABLE;
    char result[1280];
    size_t size=strlen(body);
    int n=link_dialogue_post(DIALOGUE_AGENT,body,size,result,sizeof result,deadline,active);
    mbedtls_platform_zeroize(body,size);
    cJSON_free(body);
    int action=UNAVAILABLE;
    if (active()) {
        cJSON *obj=parse_flat(result,n,sizeof result);
        if (obj) action=decode(obj,text,clip,answer,cap);
        cJSON_Delete(obj);
    }
    mbedtls_platform_zeroize(result,sizeof result);
    return action;
}
