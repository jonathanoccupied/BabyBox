// SPDX-License-Identifier: Apache-2.0
#include <limits.h>
#include <stdio.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "app_link.h"
#include "link_internal.h"
#include "media_sync.h"
#include "stream_buffer.h"
#include "esp_http_client.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "sdkconfig.h"
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif
#ifdef XT_STUDIO
#include "studio.h"
#endif
#ifdef XT_SETUP
#include "setup.h"
#endif

#if !CONFIG_MBEDTLS_HAVE_TIME_DATE || !CONFIG_ESP_HTTP_CLIENT_ENABLE_HTTPS
#error "Authenticated media downloads require TLS certificate validation"
#endif

enum { OPEN_MS=3000, READ_MS=1500, IO_BYTES=4096,
       POLL_MS=220, FINAL_WRITE_MS=800, PARTIAL_BYTES=160000, AGENT_BYTES=4096,
       SPEECH_HEADER_US=12000000, SPEECH_IDLE_US=3000000 };
// All playback state has a single owner, the media worker.
static esp_http_client_handle_t stream;
static enum { HTTP_INACTIVE, HTTP_READING, HTTP_PAUSED } transfer;
static enum { IDLE, LIVE, BUFFERED, CACHED, NAND_BUFFERED, REPLY } source;
// The worker can switch to this local package only before it has delivered
// the first byte. Different sources must never be spliced mid-frame.
static unsigned first_read_fallback;
static atomic_bool playing, audio_only;
// Only the /play client writes this during fetch_headers. Background clients
// never share its event handler. A malformed or duplicate header fails closed.
static char asset_version[33];
static bool capture_done;
static esp_err_t asset_header(esp_http_client_event_t *event)
{
    if (event->event_id!=HTTP_EVENT_ON_HEADER || !event->header_key ||
        strcasecmp(event->header_key,"X-Toy-Asset")) return ESP_OK;
    const char *value=event->header_value;
    if (asset_version[0] || !value || strlen(value)!=32 ||
        strspn(value,"0123456789abcdef")!=32) {
        strcpy(asset_version,"!");
    } else {
        memcpy(asset_version,value,sizeof asset_version);
    }
    return ESP_OK;
}

bool link_video_busy(void) { return atomic_load(&playing) && !atomic_load(&audio_only); }
bool link_playing(void) { return atomic_load(&playing); }

static void release(esp_http_client_handle_t h)
{
    if (h && esp_http_client_cleanup(h)!=ESP_OK) ESP_LOGW("xiaote_link","HTTP cleanup failed");
}

typedef struct { const char *host, *server_name, *cert; int port; } target_t;

static esp_http_client_handle_t request(const target_t *site,const char *path,int bytes,
                                        const char *mime,int timeout_ms,bool final_asr)
{
    if (!site->host || !app_link_online() || !link_key_hex()[0]) return NULL;
    const esp_http_client_config_t cfg={
        .event_handler=!strncmp(path,"/play/",6) ? asset_header : NULL,
        .host=site->host, .port=site->port, .path=path, .method=bytes ? HTTP_METHOD_POST : HTTP_METHOD_GET,
        .transport_type=HTTP_TRANSPORT_OVER_SSL, .cert_pem=site->cert, .common_name=site->server_name,
        .skip_cert_common_name_check=false, .disable_auto_redirect=true, .max_authorization_retries=-1,
        .timeout_ms=timeout_ms, .buffer_size=IO_BYTES, .buffer_size_tx=512,
    };
    esp_http_client_handle_t h=esp_http_client_init(&cfg);
    if (h && (esp_http_client_set_header(h,"X-Toy-Key",link_key_hex())!=ESP_OK ||
              (site->port==8844 && esp_http_client_set_header(h,"X-Toy-Media","mjpeg20")!=ESP_OK) ||
              (site->port==8844 && esp_http_client_set_header(h,"X-Toy-Catalog","2")!=ESP_OK) ||
              (!bytes && site->port==8844 && (!strncmp(path,"/audio/",7) || !strncmp(path,"/recordings/",12)) &&
               esp_http_client_set_header(h,"X-Toy-Audio","2")!=ESP_OK) ||
              (final_asr && esp_http_client_set_header(h,"X-Toy-Final","1")!=ESP_OK) ||
              (mime && esp_http_client_set_header(h,"Content-Type",mime)!=ESP_OK) ||
              esp_http_client_open(h,bytes)!=ESP_OK)) {
        release(h);
        return NULL;
    }
    return h;
}

#ifdef XT_STUDIO
static const target_t studio={STUDIO_HOST,"xiaote.home",STUDIO_CERT,8844};
#else
static const target_t studio={0};
#endif

static esp_http_client_handle_t begin(const target_t *site,const char *path)
{
    return request(site,path,0,NULL,OPEN_MS,false);
}

#ifndef STUDIO_AGENT
#define STUDIO_AGENT 0
#endif

static bool configured(const char *value)
{
    return value && value[0];
}

bool link_agent_enabled(void)
{
    // Local capability only. A temporary outage must not change the provider.
    return STUDIO_AGENT && configured(studio.host) && configured(studio.cert) && configured(link_key_hex());
}

// Each caller owns one HTTPS handle and its own cancellation check. Captions,
// final answers and media playback can all be in flight at the same time.
typedef struct {
    esp_http_client_handle_t client;
    int64_t deadline;
    bool (*active)(void);
} dialogue_t;

static int remaining_ms(const dialogue_t *d,int maximum)
{
    if ((d->active && !d->active()) || !app_link_online()) return 0;
    int64_t now=esp_timer_get_time();
    if (d->deadline<=now) return 0;
    int64_t ms=(d->deadline-now)/1000;
    return ms>maximum ? maximum : (int)ms;
}

static bool poll_dialogue(const dialogue_t *d)
{
    int ms=remaining_ms(d,POLL_MS);
    return ms>0 && esp_http_client_set_timeout_ms(d->client,ms)==ESP_OK;
}

static bool send_dialogue(const dialogue_t *d,const char *src,size_t bytes,int write_ms)
{
    // A synchronous write may already have sent part of a block on timeout.
    // Give the full recording extra time, but never resend a failed block.
    while (bytes) {
        int ms=remaining_ms(d,write_ms);
        if (!ms || esp_http_client_set_timeout_ms(d->client,ms)!=ESP_OK) return false;
        int want=bytes>IO_BYTES ? IO_BYTES : (int)bytes;
        int n=esp_http_client_write(d->client,src,want);
        if (n<=0 || n>want) return false;
        src+=n;
        bytes-=(size_t)n;
    }
    return true;
}

static int read_dialogue(const dialogue_t *d,char *out,size_t capacity,int *response_status)
{
    // Poll the same response after an idle timeout. Never replay a POST.
    int64_t length;
    do {
        if (!poll_dialogue(d)) return -1;
        length=esp_http_client_fetch_headers(d->client);
    } while (length==-ESP_ERR_HTTP_EAGAIN);
    // A valid rejection may have a zero-byte body. Never inspect a status
    // left behind by an incomplete header or interrupted transaction.
    if (length<0) return -1;
    int status=esp_http_client_get_status_code(d->client);
    if (response_status) *response_status=status;
    if (!length || length>INT_MAX || (size_t)length>=capacity || status!=200) return -1;
    int used=0;
    while (used<length) {
        if (!poll_dialogue(d)) return -1;
        int want=length-used>IO_BYTES ? IO_BYTES : (int)length-used;
        int n=esp_http_client_read(d->client,out+used,want);
        if (n==-ESP_ERR_HTTP_EAGAIN) continue;
        if (n<=0 || n>want || memchr(out+used,0,(size_t)n)) return -1;
        used+=n;
    }
    return esp_http_client_is_complete_data_received(d->client) ? used : -1;
}

int link_dialogue_post(dialogue_kind_t kind,const void *body,size_t len,char *out,size_t capacity,
                       int64_t deadline,bool (*active)(void))
{
    if (!out || !capacity) return -1;
    out[0]=0;
    bool partial=kind==DIALOGUE_PREVIEW || kind==DIALOGUE_FINAL;
    if (!partial && kind!=DIALOGUE_AGENT) return -1;
    if (capacity<2 || !body || !len || !link_agent_enabled() ||
        (partial ? len>PARTIAL_BYTES || len%2 : len>AGENT_BYTES)) return -1;
    dialogue_t d={.deadline=deadline,.active=active};
    int ms=remaining_ms(&d,OPEN_MS);
    if (!ms) return -1;
    d.client=request(&studio,partial ? "/partial" : "/agent",(int)len,
                     partial ? "application/octet-stream" : "application/json",ms,kind==DIALOGUE_FINAL);
    if (!d.client) return -1;
    int write_ms=kind==DIALOGUE_FINAL ? FINAL_WRITE_MS : POLL_MS;
    int n=send_dialogue(&d,body,len,write_ms) ? read_dialogue(&d,out,capacity,NULL) : -1;
    release(d.client);
    if (n<=0 || !remaining_ms(&d,1)) {
        out[0]=0;
        return -1;
    }
    out[n]=0;
    return n;
}

// Paired speech stays on the Studio transport. Never retry on another provider.
// The recognition worker hands a single stable PCM allocation to the player.
static int64_t speech_window(int64_t end,int64_t us)
{
    int64_t until=esp_timer_get_time()+us;
    return until<end ? until : end;
}

static bool read_speech(dialogue_t *d,int64_t end,volc_output_t *out)
{
    int64_t bytes;
    do {
        if (!poll_dialogue(d)) return false;
        bytes=esp_http_client_fetch_headers(d->client);
    } while (bytes==-ESP_ERR_HTTP_EAGAIN);
    if (bytes<=0 || bytes>640000 || bytes%2 || !remaining_ms(d,1) ||
        esp_http_client_get_status_code(d->client)!=200) return false;
    d->deadline=speech_window(end,SPEECH_IDLE_US);
#ifdef ESP_PLATFORM
    out->pcm=heap_caps_malloc((size_t)bytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
#else
    out->pcm=malloc((size_t)bytes);
#endif
    if (!out->pcm) return false;
    while (out->bytes<(size_t)bytes) {
        if (!poll_dialogue(d)) return false;
        int want=(int)(bytes-out->bytes);
        if (want>IO_BYTES) want=IO_BYTES;
        int n=esp_http_client_read(d->client,(char *)out->pcm+out->bytes,want);
        if (n==-ESP_ERR_HTTP_EAGAIN) continue;
        if (n<=0 || n>want) return false;
        out->bytes+=(size_t)n; // Include late bytes in the cleanup wipe.
        if (!remaining_ms(d,1)) return false;
        // Renew only on new bytes. A timeout never restarts the synthesis POST.
        d->deadline=speech_window(end,SPEECH_IDLE_US);
        if (out->progress && !out->progress(out->context)) return false;
    }
    return esp_http_client_is_complete_data_received(d->client) && remaining_ms(d,1)>0;
}

bool link_speak(const char *text,int64_t deadline,bool (*active)(void),volc_output_t *out)
{
    if (!text || !*text || strlen(text)>256 || !out || out->pcm || out->bytes ||
        !link_agent_enabled()) return false;
    dialogue_t d={.deadline=speech_window(deadline,SPEECH_HEADER_US),.active=active};
    int ms=remaining_ms(&d,OPEN_MS);
    if (!ms) return false;
    // Plain UTF-8 is the complete body. Do not interpolate user text into JSON.
    int n=(int)strlen(text);
    d.client=request(&studio,"/speak",n,"text/plain",ms,false);
    if (!d.client) return false;
    bool ok=send_dialogue(&d,text,n,POLL_MS) && read_speech(&d,deadline,out);
    release(d.client);
    return ok;
}

static bool idle_transfer(void) { return !link_playing(); }

// The server deduplicates retries by result ID. A redirect, truncated
// response, or a 200 page from a legacy handler is not an acknowledgment.
int link_upload_learning(const char *body, size_t bytes)
{
    if (!body || !bytes || bytes > 512 || link_playing()) return LEARN_RETRY;
    dialogue_t d = {.deadline = esp_timer_get_time() + 5000000, .active = idle_transfer};
    d.client = request(&studio, "/learn/result", (int)bytes, "application/json", OPEN_MS,false);
    if (!d.client) return LEARN_RETRY;
    char reply[3];
    int status = 0;
    bool ok = send_dialogue(&d, body, bytes, POLL_MS) && read_dialogue(&d, reply, sizeof reply, &status) == 2 &&
              !memcmp(reply, "ok", 2);
    release(d.client);
    if (!remaining_ms(&d, 1)) return LEARN_RETRY;
    if (status == LEARN_INVALID || status == LEARN_CONFLICT) return status;
    return ok ? LEARN_SAVED : LEARN_RETRY;
}

// Only completed, locally saved voice messages can enter this upload path.
// A missing or partial receipt is retried under the same recording ID.
static bool send_message(esp_http_client_handle_t h,const char *src,size_t bytes)
{
    static const char receipt[]="{\"saved\":true}";
    char reply[sizeof receipt-1];
    while (bytes && !link_playing()) {
        int count=bytes>IO_BYTES ? IO_BYTES : (int)bytes;
        int sent=esp_http_client_write(h,src,count);
        if (sent<=0 || sent>count) return false;
        src+=sent;
        bytes-=(size_t)sent;
    }
    if (bytes || link_playing() || esp_http_client_fetch_headers(h)!=(int64_t)sizeof reply ||
        esp_http_client_get_status_code(h)!=200) return false;
    for (int offset=0;offset<(int)sizeof reply;) {
        int left=(int)sizeof reply-offset;
        int n=esp_http_client_read(h,reply+offset,left);
        if (n<=0 || n>left) return false;
        offset+=n;
    }
    return esp_http_client_is_complete_data_received(h) && !memcmp(reply,receipt,sizeof reply);
}

bool link_upload_recording(const char *id,const void *pcm,size_t bytes)
{
    if (!id || strlen(id)!=32 || strspn(id,"0123456789abcdef")!=32 ||
        !pcm || !bytes || bytes>640000 || bytes%2 || link_playing()) return false;
    char path[48]="/recordings/";
    memcpy(path+12,id,33);
    esp_http_client_handle_t h=request(&studio,path,(int)bytes,"application/octet-stream",OPEN_MS,false);
    if (!h) return false;
    bool ok=send_message(h,pcm,bytes);
    release(h);
    return ok;
}

static int download(const target_t *site,const char *path,void *dst,size_t capacity,
                    bool (*consume)(const void *,size_t))
{
    // Never run a competing studio download, NAND flush or PSRAM fill
    // through playback. The sync task already discards incomplete snapshots.
    bool card=!strncmp(path,"/audio/",7) || !strncmp(path,"/recordings/",12);
    if (site==&studio && (card ? link_video_busy() : link_playing())) return -1;
    esp_http_client_handle_t h=begin(site,path);
    if (!h) return -1;
    int64_t len=esp_http_client_fetch_headers(h);
    int result=-1;
    if (len<=0 || len>INT_MAX || (size_t)len>capacity || (consume && (size_t)len!=capacity) ||
        esp_http_client_get_status_code(h)!=200 ||
        esp_http_client_set_timeout_ms(h,READ_MS)!=ESP_OK) goto done;
    int used=0;
    while (used<len) {
        if (site==&studio && (card ? link_video_busy() : link_playing())) goto done;
        int want=len-used>IO_BYTES ? IO_BYTES : (int)len-used;
        int n=esp_http_client_read(h,(char*)dst+(consume?0:used),want);
        if (n<=0 || n>want || (consume && !consume(dst,(size_t)n))) goto done;
        used+=n;
    }
    if (esp_http_client_is_complete_data_received(h)) result=used;
done:
    release(h);
    return result;
}

int link_card_download(const char *path,void *dst,size_t capacity)
{
    if (!path || !dst || !capacity || capacity>1024 ||
        (strncmp(path,"/audio/",7) && strncmp(path,"/recordings/",12))) return -1;
    return download(&studio,path,dst,capacity,NULL);
}

int link_download(const char *path,void *dst,size_t capacity)
{
    if (!path || !dst || !capacity ||
        (strcmp(path,"/sync") && strncmp(path,"/sync/",6) && strcmp(path,"/learn/deck") &&
         strcmp(path,"/recordings/permission"))) return -1;
    return download(&studio,path,dst,capacity,NULL);
}

bool link_fetch(const char *path,size_t size,bool (*consume)(const void *,size_t))
{
    if (!path || strncmp(path,"/sync/",6) || !consume || !size || size>INT_MAX) return false;
    void *chunk=malloc(IO_BYTES);
    if (!chunk) return false;
    int result=download(&studio,path,chunk,size,consume);
    free(chunk);
    return result==(int)size;
}

int link_setup(void *dst,size_t capacity)
{
#ifdef XT_SETUP
    const target_t local={SETUP_HOST,"xiaote.setup",SETUP_CERT,8846};
    return download(&local,"/setup",dst,capacity,NULL);
#else
    (void)dst;
    (void)capacity;
    return -1;
#endif
}

static int receive(void *dst,size_t bytes)
{
    int len=bytes>IO_BYTES ? IO_BYTES : (int)bytes;
    int got=esp_http_client_read(stream,dst,len);
    if (got<0 || got>len || (!got && !esp_http_client_is_complete_data_received(stream))) return -1;
    return got;
}

static bool open_cached(unsigned clip,unsigned start_ms,unsigned *skipped_ms)
{
    if (media_cached_open(clip)) {
        if (start_ms && skipped_ms) *skipped_ms=media_cached_seek_music(start_ms);
        // Keep PSRAM reads direct. A NAND read can otherwise block a 25 ms
        // PCM quantum while the filesystem fetches the next cache window.
        source=media_cached_needs_prefetch() && stream_buffer_start_local(media_cached_read)
               ? NAND_BUFFERED : CACHED;
        return true;
    }
    return false;
}

static bool open_live(unsigned clip, bool *denied)
{
    char path[24];
    int len=snprintf(path,sizeof(path),"/play/%u",clip);
    if (len<=0 || len>=(int)sizeof(path) || !studio.host ||
        !app_link_online() || !link_key_hex()[0]) return false;
    asset_version[0]=0;
    link_wifi_stream(true);
    esp_http_client_handle_t h=begin(&studio,path);
    if (!h) {
        link_wifi_stream(false);
        return false;
    }
    int64_t bytes=esp_http_client_fetch_headers(h);
    int status=bytes<0 ? 0 : esp_http_client_get_status_code(h);
    *denied=status==401 || status==403 || status==404 || status==410;
    if (bytes<0 || status!=200 ||
        esp_http_client_set_timeout_ms(h,READ_MS)!=ESP_OK) {
        release(h);
        link_wifi_stream(false);
        return false;
    }
    capture_done=false;
    if (bytes>0 && (uint64_t)bytes<=SIZE_MAX) media_capture_begin(clip,asset_version,(size_t)bytes);
    stream=h;
    transfer=HTTP_READING;
    source=stream_buffer_start(receive) ? BUFFERED : LIVE;
    return true;
}

static bool open_source(unsigned clip,unsigned start_ms,unsigned *skipped_ms)
{
    if (source!=IDLE || !clip || clip>0x7ffffffe) return false;
    if (clip>=0x60000000) {
        if (!reply_open(clip)) return false;
        source=REPLY;
        return true;
    }
    bool denied=false;
    if (media_prefer_stream(clip)) {
        if (!open_live(clip,&denied)) return !denied && open_cached(clip,start_ms,skipped_ms);
        first_read_fallback=clip;
        return true;
    }
    return open_cached(clip,start_ms,skipped_ms) || open_live(clip,&denied);
}

static bool open_media(unsigned clip,unsigned start_ms,unsigned *skipped_ms)
{
    if (source!=IDLE) return false;
    atomic_store(&audio_only,clip<0x60000000u && media_audio_tile(clip)!=0);
    atomic_store(&playing,true);
    if (open_source(clip,start_ms,skipped_ms)) return true;
    atomic_store(&playing,false);
    return false;
}

bool app_link_open(unsigned clip)
{
    return open_media(clip,0,NULL);
}

bool app_link_open_music(unsigned clip, unsigned start_ms, unsigned *skipped_ms)
{
    if (!skipped_ms) return false;
    *skipped_ms=0;
    return clip && clip<0x60000000u && open_media(clip,start_ms,skipped_ms);
}

void app_link_stream_pause(bool paused)
{
    if (transfer == HTTP_INACTIVE || paused == (transfer == HTTP_PAUSED)) return;
    transfer = paused ? HTTP_PAUSED : HTTP_READING;
    link_wifi_stream(!paused);
}

static int read_source(void *dst,size_t bytes)
{
    if (source==REPLY) return reply_read(dst,bytes);
    if (source==CACHED) return media_cached_read(dst,bytes);
    if (source==BUFFERED || source==NAND_BUFFERED) return stream_buffer_read(dst,bytes);
    return receive(dst,bytes);
}

static void close_source(void)
{
    first_read_fallback=0;
    if (source==BUFFERED || source==NAND_BUFFERED) stream_buffer_stop();
    if (source==REPLY) reply_close();
    if (source==CACHED || source==NAND_BUFFERED) media_cached_close();
    if (stream) {
        media_capture_end(capture_done);
        release(stream);
        link_wifi_stream(false);
    }
    stream=NULL;
    transfer=HTTP_INACTIVE;
    source=IDLE;
}

int app_link_read(void *dst,size_t bytes)
{
    if (!dst || !bytes || source==IDLE) return -1;
    const int n=read_source(dst,bytes);
    const unsigned fallback=first_read_fallback;
    first_read_fallback=0;
    if (n>0 && stream) media_capture_write(dst,(size_t)n);
    if (n<=0 && stream) {
        capture_done=n==0;
        transfer=HTTP_INACTIVE;
        link_wifi_stream(false);
    }
    if (n>0 || !fallback) return n;
    // Join any HTTPS producer before releasing its transport. Keep playback
    // active so a competing catalog refresh cannot start in the handover.
    close_source();
    if (!open_cached(fallback,0,NULL)) return -1;
    return read_source(dst,bytes);
}

void app_link_close(void)
{
    close_source();
    atomic_store(&playing,false);
}

static bool read_prefix(esp_http_client_handle_t h,uint8_t *dst,size_t bytes)
{
    while (bytes && !link_video_busy()) {
        int want=bytes>IO_BYTES ? IO_BYTES : (int)bytes;
        int n=esp_http_client_read(h,(char *)dst,want);
        if (n<=0 || n>want) return false;
        bytes-=(size_t)n;
        dst+=n;
    }
    return !bytes;
}

size_t link_preview(const char *path,void *dst,size_t capacity)
{
    if (!path || (strncmp(path,"/sync/",6) && strncmp(path,"/thumb/",7)) || !dst || capacity<4 || link_video_busy()) return 0;
    esp_http_client_handle_t h=begin(&studio,path);
    if (!h) return 0;
    int64_t size=esp_http_client_fetch_headers(h);
    size_t result=0;
    uint8_t *p=dst;
    if (size>=4 && esp_http_client_get_status_code(h)==200 &&
        esp_http_client_set_timeout_ms(h,READ_MS)==ESP_OK && read_prefix(h,p,4)) {
        size_t jpeg=p[0] | ((size_t)p[1]<<8) | ((size_t)p[2]<<16) | ((size_t)(p[3]&127)<<24);
        size_t packet=4+((p[3]&128) ? 1600 : 3200)+jpeg;
        if (jpeg>=4 && jpeg<=196608 && packet<=capacity && (int64_t)packet<=size &&
            read_prefix(h,p+4,packet-4)) result=packet;
    }
    release(h);
    return result;
}
