// SPDX-License-Identifier: Apache-2.0
#include "app_link.h"
#include "link_internal.h"
#include "media_sync.h"
#include "talk.h"
#include "toy_memory.h"
#include "volc_voice.h"
#include "cJSON.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mbedtls/platform_util.h"
#include "nvs.h"
#ifdef ESP_PLATFORM
#include "esp_log.h"
#endif
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { NO_ACTION=12, LISTEN=4, HOME=10, RECORD=5, PAUSE=6, RESUME=7, REPEAT=11, MISS=20, CLARIFY=21,
       CHOICE_US=30000000,
       PREFILL_BYTES=4800, // 150 ms of mono 16-bit PCM at 16 kHz
       STALL_US=360000, PAIRED_STALL_US=1200000, MAX_SAMPLES=80000,
       REPLY_MIN=0x60000000, REPLY_MAX=0x7ffffffe,
       STAGE_US=13500000, MAX_TURN_US=30000000, EMPTY_ASR=28, UNAVAILABLE=29 };

typedef struct { char ark[128],speech[128]; } keys_t;
enum audio_state { FILLING, COMPLETE, BROKEN };
typedef struct {
    unsigned id, session;
    int64_t expires, deadline;
    volc_output_t output; // Worker appends. Pointer immutable after publication.
    atomic_size_t available;
    atomic_uint refs;
    atomic_int state;
    char caption[257];
    bool audible, paired;
    bool published; // Recognition worker only.
} audio_t;
typedef struct {
    keys_t keys;
    const int16_t *pcm;
    size_t count;
    char heard[769], hint[160];
    talk_result_t result;
    unsigned session;
    int64_t deadline;
} turn_t;

// One producer reference lasts through HTTP cleanup. A second reference
// moves atomically from pending to the player, then back for replay.
static _Atomic(audio_t *) pending;
static atomic_uint session;
static audio_t *playing; // media worker only
static size_t position;
static int64_t last_turn,choice_deadline;
static unsigned last_session,last_id; // recognition worker only
static void (*reply_started)(void); // Registered before the worker starts.
static bool (*reply_ready)(unsigned clip);
static bool (*turn_active)(void);

static bool still_listening(void)
{
    return last_session==atomic_load(&session) && (!turn_active || turn_active());
}

void app_link_on_turn_active(bool (*active)(void))
{
    turn_active=active;
    volc_on_turn_active(still_listening);
}

void app_link_on_reply_ready(bool (*notify)(unsigned clip))
{
    reply_ready=notify;
}

void app_link_on_reply_start(void (*notify)(void))
{
    reply_started=notify;
}

static void wipe_free(void *data,size_t n)
{
    if (data) {
        mbedtls_platform_zeroize(data,n);
        free(data);
    }
}

static void drop(audio_t *audio)
{
    if (!audio || atomic_fetch_sub(&audio->refs,1)!=1) return;
    wipe_free(audio->output.pcm,audio->output.bytes);
    wipe_free(audio,sizeof *audio);
}

void app_link_end_dialogue(void)
{
    // Called from the render task, never while holding a network lock.
    atomic_fetch_add(&session,1);
    caption_set("");
}

static bool current(audio_t *a)
{
    return a && a->session==atomic_load(&session) && a->expires>esp_timer_get_time()
           && atomic_load(&a->state)!=BROKEN;
}

static void offer(audio_t *a)
{
    audio_t *empty=NULL;
    if (!current(a) || !atomic_compare_exchange_strong(&pending,&empty,a)) drop(a);
}

bool reply_open(unsigned clip)
{
    if (playing) return false;
    audio_t *a=atomic_exchange(&pending,NULL);
    if (!current(a) || a->id!=clip) { offer(a); return false; }
    playing=a;
    position=0;
    caption_progress(a->caption,0,atomic_load(&a->available),atomic_load(&a->state)==COMPLETE);
    return true;
}

int reply_read(void *dst,size_t count)
{
    if (!playing || !dst || count<2) return -1;
    int64_t until=esp_timer_get_time()+(playing->paired ? PAIRED_STALL_US : STALL_US);
    for (;;) {
        int state=atomic_load(&playing->state);
        if (state==BROKEN || playing->session!=atomic_load(&session)) return -1;
        size_t bytes=atomic_load(&playing->available)-position;
        if (bytes || state==COMPLETE) {
            if (bytes>count) bytes=count & ~(size_t)1;
            memcpy(dst,playing->output.pcm+position,bytes);
            position+=bytes;
            if ((bytes || state==COMPLETE) && current(playing))
                caption_progress(playing->caption,position,atomic_load(&playing->available),state==COMPLETE);
            return (int)bytes;
        }
        if (esp_timer_get_time()>=until) {
            int expected=FILLING;
            if (atomic_compare_exchange_strong(&playing->state,&expected,BROKEN)) return -1;
            continue;
        }
        vTaskDelay(1);
    }
}

void reply_close(void)
{
    offer(playing);
    playing=NULL;
}

static bool valid_key(const char *s)
{
    if (!s || !s[0]) return false;
    for (size_t i=0; i<128; i++) {
        if (!s[i]) return true;
        if (s[i]<'!' || s[i]>'~') return false;
    }
    return false;
}

static bool provision(keys_t *keys)
{
    char body[640]={0};
    int n=link_setup(body,sizeof body-1);
    cJSON *doc=n>0 && n<(int)sizeof body ? cJSON_ParseWithOpts(body,NULL,1) : NULL;
    char *ark=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(doc,"ark"));
    char *speech=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(doc,"speech"));
    bool valid=valid_key(speech) && (link_agent_enabled() || valid_key(ark));
    if (valid) {
        if (valid_key(ark)) memcpy(keys->ark,ark,strlen(ark)+1);
        memcpy(keys->speech,speech,strlen(speech)+1);
    }
    if (ark) mbedtls_platform_zeroize(ark,strlen(ark));
    if (speech) mbedtls_platform_zeroize(speech,strlen(speech));
    cJSON_Delete(doc);
    mbedtls_platform_zeroize(body,sizeof body);
    if (!valid) return false;
    nvs_handle_t h;
    if (nvs_open("xt_voice",NVS_READWRITE,&h)!=ESP_OK) return false;
    bool ok=nvs_set_blob(h,"providers",keys,sizeof *keys)==ESP_OK && nvs_commit(h)==ESP_OK;
    nvs_close(h);
    return ok;
}

static bool __attribute__((unused)) load_keys(keys_t *keys)
{
    nvs_handle_t h;
    size_t n=sizeof *keys;
    esp_err_t err=nvs_open("xt_voice",NVS_READONLY,&h);
    if (err==ESP_OK) {
        err=nvs_get_blob(h,"providers",keys,&n);
        nvs_close(h);
    }
    // Never replace an unreadable or corrupted credential with one from the network.
    if (err==ESP_ERR_NVS_NOT_FOUND) return provision(keys);
    return err==ESP_OK && n==sizeof *keys && valid_key(keys->speech) &&
           (link_agent_enabled() || valid_key(keys->ark));
}

static bool active(turn_t *t)
{
    return still_listening() && esp_timer_get_time()<t->deadline;
}

static void publish_clip(audio_t *a)
{
    a->published=true;
    atomic_fetch_add(&a->refs,1);
    drop(atomic_exchange(&pending,a));
#ifdef ESP_PLATFORM
    ESP_LOGI("xiaote_voice","first_pcm_ms=%lu buffered_ms=%u",
             (unsigned long)((esp_timer_get_time()-last_turn)/1000),
             (unsigned)(atomic_load(&a->available)/32));
#endif
}

static bool append_pcm(void *context)
{
    audio_t *a=context;
    if (!current(a) || esp_timer_get_time()>=a->deadline) return false;
    // An odd final byte may be paired with the next line, never play it alone.
    size_t available=a->output.bytes & ~(size_t)1;
    // The provider can finish successfully with a silent clip. Scan only
    // newly decoded, complete S16LE samples before waking the player.
    for (size_t i=atomic_load(&a->available); !a->audible && i<available; i+=2) {
        int16_t sample=(int16_t)(a->output.pcm[i] | (a->output.pcm[i+1]<<8));
        a->audible=sample>32 || sample< -32;
    }
    atomic_store(&a->available,available);
    if (!a->audible || a->published || !reply_ready || available<PREFILL_BYTES) return true;
    publish_clip(a);
    return reply_ready(a->id);
}

static void invalidate_clip(audio_t *a)
{
    atomic_store(&a->state,BROKEN);
    audio_t *expected=a;
    if (atomic_compare_exchange_strong(&pending,&expected,NULL)) drop(a);
}

static int say(turn_t *t,unsigned *clip)
{
    if (!active(t)) return NO_ACTION;
    audio_t *a=calloc(1,sizeof *a);
    if (!a) return UNAVAILABLE;
    atomic_init(&a->refs,1);
    atomic_init(&a->available,0);
    atomic_init(&a->state,FILLING);
    last_id=(last_id<REPLY_MIN || last_id>=REPLY_MAX) ? REPLY_MIN : last_id+1;
    a->id=last_id;
    strcpy(a->caption,t->result.answer);
    a->session=t->session;
    a->paired=link_agent_enabled();
    // A validated answer unlocks synthesis. The transport applies a shorter
    // first-byte and progress timeout inside this absolute wall-clock cap.
    if (a->paired) t->deadline=last_turn+MAX_TURN_US;
    a->deadline=t->deadline;
    a->expires=esp_timer_get_time()+60000000;
    a->output=(volc_output_t){.progress=append_pcm,.context=a};
    if (reply_started) reply_started();
    bool ok=a->paired
            ? link_speak(t->result.answer,t->deadline,still_listening,&a->output)
            : volc_tts_stream(t->deadline,t->keys.speech,t->result.answer,&a->output);
    int expected=FILLING;
    if (!ok || !active(t) || !a->audible || !a->output.pcm || !a->output.bytes || a->output.bytes%2 ||
        !atomic_compare_exchange_strong(&a->state,&expected,COMPLETE)) {
        invalidate_clip(a);
        drop(a);
        return UNAVAILABLE;
    }
    if (!a->published) publish_clip(a);
    *clip=a->id;
    drop(a);
    return LISTEN;
}

static void clear_choices(void)
{
    media_clear_choices();
    choice_deadline=0;
}

static int selected(turn_t *t,int result)
{
    int64_t now=esp_timer_get_time();
    choice_deadline=media_has_choices() ? now+CHOICE_US : 0;
    const char *what=result==MISS ? "没有找到。" : result==CLARIFY ? "请补充特点。" : "已请求播放。";
    char reply[256];
    snprintf(reply,sizeof reply,"%s%s",t->result.query,what);
    talk_remember(t->heard,reply,now/1000000);
    return result;
}

static int execute(turn_t *t,unsigned *clip)
{
    talk_result_t *r=&t->result;
    int action=r->action;
    if (!action) {
        clear_choices();
        int spoken=say(t,clip);
        if (spoken==LISTEN) talk_remember(t->heard,r->answer,esp_timer_get_time()/1000000);
        return spoken;
    }
    if (action==HOME || action==RECORD) {
        clear_choices();
        talk_reset();
        toy_memory_end_turns();
        return action;
    }
    if (action>LISTEN || (action==LISTEN && !r->query[0])) {
        if (action!=PAUSE && action!=RESUME && action!=REPEAT) clear_choices();
        return action;
    }
    int result=media_select(action,r->query,clip);
    if (result==MISS && !r->query[0]) result=action;
    return selected(t,result);
}

static int decide(turn_t *t,unsigned *clip)
{
    bool paired=link_agent_enabled();
    asr_result_t nas=ASR_FAILED, direct=ASR_FAILED;
    if (paired)
        nas=agent_transcribe_result(t->pcm,t->count,t->deadline,still_listening,
                                    t->heard,sizeof t->heard);
    if (!paired && active(t))
        direct=volc_asr_result(t->deadline,t->keys.speech,t->pcm,t->count,t->heard,sizeof t->heard);
    if (!still_listening()) return NO_ACTION;
    if (nas!=ASR_TEXT && direct!=ASR_TEXT)
        return nas==ASR_EMPTY || direct==ASR_EMPTY ? EMPTY_ASR : UNAVAILABLE;
    if (!active(t)) return UNAVAILABLE;
#ifdef ESP_PLATFORM
    ESP_LOGI("xiaote_voice","final_asr_ms=%lu",(unsigned long)((esp_timer_get_time()-last_turn)/1000));
#endif
    caption_set(t->heard);
    if (talk_end(t->heard)) { clear_choices(); talk_reset(); toy_memory_end_turns(); return HOME; }
    // Secrets and local facts never enter chat history or the chat endpoint.
    if (!paired && toy_memory_turn(t->heard,t->result.answer,sizeof t->result.answer)) {
        clear_choices();
        talk_reset();
        return say(t,clip);
    }
    if (toy_memory_is_private(t->heard)) {
        clear_choices();
        strcpy(t->result.answer,"这些小秘密，留给家里人听吧。");
        return say(t,clip);
    }
    if (paired) {
        // Recognition completed. Give the model its own window, including
        // transport, without allowing a slow request to restart the turn.
        int64_t until=esp_timer_get_time()+STAGE_US;
        t->deadline=until<last_turn+MAX_TURN_US ? until : last_turn+MAX_TURN_US;
        int action=agent_turn(t->heard,t->session,t->deadline,still_listening,clip,
                              t->result.answer,sizeof t->result.answer);
        if (!active(t)) return NO_ACTION;
        return action ? action : say(t,clip);
    }
    if (esp_timer_get_time()>=choice_deadline) clear_choices();
    int choice=media_followup(t->heard,clip);
    if (choice) return selected(t,choice);
    int transport=talk_transport(t->heard);
    if (transport) {
        t->result.action=transport;
        return execute(t,clip);
    }
    toy_memory_context(t->heard,t->hint,sizeof t->hint);
    char *body=talk_request(t->heard,t->hint,esp_timer_get_time()/1000000);
    if (!body) return UNAVAILABLE;
    char *response=volc_chat(t->deadline, t->keys.ark,body);
    wipe_free(body,strlen(body));
    if (!response) return UNAVAILABLE;
    bool valid=active(t) && talk_parse(t->heard,response,&t->result);
    wipe_free(response,strlen(response));
    return valid ? execute(t,clip) : UNAVAILABLE;
}

int app_link_recognize(const int16_t *pcm,size_t count,unsigned *clip)
{
    if (!clip) return 0;
    *clip=0;
    if (!pcm || !count || count>MAX_SAMPLES || !app_link_online()) return 0;
    turn_t *t=calloc(1,sizeof *t);
    if (!t) return 0;
    t->pcm=pcm;
    t->count=count;
    t->session=atomic_load(&session);
    int64_t started=esp_timer_get_time();
    t->deadline=started+STAGE_US;
    if (t->session!=last_session || started-last_turn>=90000000) {
        clear_choices();
        toy_memory_end_turns();
        talk_reset();
        last_session=t->session;
        drop(atomic_exchange(&pending,NULL));
    }
    last_turn=started;
    // Public firmware ignores previously stored cloud credentials, even after an upgrade.
    bool ready=active(t) && link_agent_enabled();
#if !defined(XT_STUDIO) && (!defined(ESP_PLATFORM) || defined(XT_SETUP))
    if (!ready && active(t)) ready=load_keys(&t->keys);
#endif
    int result=ready && active(t) ? decide(t,clip) : 0;
    if (!active(t)) {
        // The fallback request timing out does not erase an explicit empty
        // response from the first provider. Cancellation always wins.
        if (!still_listening()) result=NO_ACTION;
        else if (result!=EMPTY_ASR) result=UNAVAILABLE;
        *clip=0;
    }
#ifdef ESP_PLATFORM
    ESP_LOGI("xiaote_voice","ready=%u recognized=%u result=%d elapsed_ms=%lu",
             (unsigned)ready,(unsigned)(t->heard[0]!=0),result,
             (unsigned long)((esp_timer_get_time()-last_turn)/1000));
#endif
    wipe_free(t,sizeof *t);
    return result;
}
