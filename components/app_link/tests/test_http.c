// SPDX-License-Identifier: Apache-2.0
#include "http.h"
#include <stdlib.h>
#include "app_link.h"
#include "link_internal.h"
#include <assert.h>
#include <limits.h>
#include <string.h>

static bool connected = true;
static const unsigned char preview[4+1600+4]={4,0,0,128,[1604]=255,216,255,217};
static bool previewing;
static bool buffered, disk, streaming;
static unsigned wifi_changes;
void link_wifi_stream(bool active)
{
    if (active) assert(connected && !streaming);
    streaming=active;
    ++wifi_changes;
}
static int64_t now;
static const int16_t samples[5000] = {1, 2, 3, 4, 5};
static struct fake_client {
    bool active, credential, post, type, fast, catalog, speak, final;
    int written, got;
    int length, timeout, header_calls, read_calls;
    const char *reply;
} client, partial, agent;
static const char *study_reply="ok";
static int study_status;
static const char *partial_reply="{\"text\":\"听音乐\"}";
static const char *agent_reply="{\"action\":27,\"clip\":1}";
static const char json[4096] = "{}";
static const char pcm[160000] = {0,1,2,3};
static bool authorized=true, running=true;
static int voice_opens;
static bool active(void) { return running; }
static enum { GOOD, OOM, HEADER, TLS, WRITE, STATUS, LENGTH, BODY, TRUNCATE, SHORT,
              INVALID, REVOKED, TIMEOUT, CHUNKED,
              POLL_FAIL, NUL_BODY, LATE, OVERWRITE, OVERREAD, STALLED, CANCEL_OPEN,
              CANCEL_WRITE, CANCEL_HEADER, CANCEL_READ, CANCEL_LAST,
              RETRY_POLL, OVERLAP, SLOW_PCM, NO_HEADERS, NO_PCM, UPLOAD_GAP } mode;
bool app_link_online(void) { return connected; }
const char *link_key_hex(void) { return authorized ? "mock" : ""; }
int64_t esp_timer_get_time(void) { return now; }

esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t *cfg)
{
    bool is_pcm=!strcmp(cfg->path,"/partial"), is_agent=!strcmp(cfg->path,"/agent") || !strcmp(cfg->path,"/speak");
    assert(strcmp(cfg->host, STUDIO_HOST) == 0 && cfg->port == 8844);
    assert(cfg->transport_type == HTTP_TRANSPORT_OVER_SSL);
    assert(!cfg->skip_cert_common_name_check && !strcmp(cfg->common_name, "xiaote.home"));
    assert(!strcmp(cfg->cert_pem, STUDIO_CERT));
    assert(cfg->disable_auto_redirect && cfg->max_authorization_retries == -1);
    assert(cfg->timeout_ms > 0 && cfg->timeout_ms <= 5000);
    bool post = cfg->method == HTTP_METHOD_POST;
    assert(post || cfg->method == HTTP_METHOD_GET);
    if (!strcmp(cfg->path,"/learn/result")) {
        assert(!agent.active && !streaming && post && !cfg->event_handler);
        if (mode == OOM) return NULL;
        agent=(struct fake_client){.active=true,.post=true,.reply=study_reply};
        return &agent;
    }
    if (is_pcm || is_agent) {
        assert(post && !cfg->event_handler && authorized && connected && running);
        ++voice_opens;
        if (mode == OOM) return NULL;
        struct fake_client *h = is_pcm ? &partial : &agent;
        assert(!h->active && cfg->timeout_ms <= (h==&agent ? 3000 : 1200));
        *h=(struct fake_client){.active=true,.post=true,.reply=is_pcm ? partial_reply : agent_reply,.speak=!strcmp(cfg->path,"/speak")};
        return h;
    }
    assert(!client.active);
    assert(streaming == !strncmp(cfg->path,"/play/",6));
    if (post) assert(!strcmp(cfg->path,"/recordings/0123456789abcdef0123456789abcdef"));
    else assert((!strcmp(cfg->path,"/recordings/permission") || !strcmp(cfg->path,"/learn/deck") || !strcmp(cfg->path,"/recordings/b/info") || !strcmp(cfg->path,"/audio/6/a") || !strcmp(cfg->path,"/play/123") || !strcmp(cfg->path,"/play/7") || !strcmp(cfg->path,"/sync") || !strcmp(cfg->path,"/sync/2/a")));
    if (mode == OOM) return NULL;
    client = (struct fake_client){.active=true, .post=post};
    if (streaming) {
        esp_http_client_event_t event={HTTP_EVENT_ON_HEADER,"x-toy-asset","0123456789abcdef0123456789abcdef"};
        assert(cfg->event_handler && cfg->event_handler(&event)==ESP_OK);
    } else assert(!cfg->event_handler);
    return &client;
}
static unsigned audio_headers, final_headers;
int esp_http_client_set_header(esp_http_client_handle_t h, const char *name, const char *value)
{
    if (!strcmp(name,"X-Toy-Final")) {
        assert(h==&partial && !strcmp(value,"1"));
        h->final=true;
        ++final_headers;
    }
    if (!strcmp(name,"X-Toy-Audio")) { assert(!strcmp(value,"2")); ++audio_headers; }
    if (!strcmp(name, "X-Toy-Key")) h->credential = !strcmp(value, "mock");
    if (!strcmp(name, "X-Toy-Catalog")) h->catalog = !strcmp(value, "2");
    if (!strcmp(name, "X-Toy-Media")) h->fast = !strcmp(value, "mjpeg20");
    if (!strcmp(name, "Content-Type")) h->type = !strcmp(value, h->speak ? "text/plain" : h==&agent ? "application/json" : "application/octet-stream");
    return mode == HEADER ? -1 : ESP_OK;
}
int esp_http_client_set_timeout_ms(esp_http_client_handle_t h, int ms)
{
    assert(h->active && ms > 0 && ms <= 5000);
    h->timeout=ms;
    return mode==POLL_FAIL ? -1 : ESP_OK;
}
int esp_http_client_open(esp_http_client_handle_t h, int len)
{
    assert(h->active && h->credential && h->fast && h->catalog);
    if (h->reply) {
        assert(h->post && h->type && len>0);
        assert(h==&partial ? len<=160000 && !(len%2) : len<=4096);
        h->length=len;
        if (mode==CANCEL_OPEN) running=false;
    } else assert(h->post ? h->type && len == sizeof(samples) : !len);
    return mode == TLS ? -1 : ESP_OK;
}
int esp_http_client_write(esp_http_client_handle_t h, const char *data, int len)
{
    if (h->reply) {
        assert(running && h->timeout>0 && len>0 && len<=4096 && h->written+len<=h->length);
        assert(data==(h==&partial ? pcm : json)+h->written);
        assert(h->timeout<=(h->final ? 800 : 220));
        if (mode==UPLOAD_GAP && !h->written) {
            if (h->timeout<670) return 0;
            now+=670000;
        }
        if (mode==CANCEL_WRITE) running=false;
        if (mode==OVERWRITE) return len+1;
    } else assert(h->post && data == (char *)samples + h->written && len > 0);
    int n = len > 37 ? 37 : len;
    h->written += n;
    return mode == WRITE ? 0 : n;
}
int64_t esp_http_client_fetch_headers(esp_http_client_handle_t h)
{
    if (h->reply) {
        assert(h->written==h->length && running && h->timeout>0 && h->timeout<=220);
        if (mode==OVERLAP && h==&partial) {
            char reply[64];
            assert(streaming && client.active);
            assert(link_dialogue_post(DIALOGUE_AGENT,json,2,reply,sizeof reply,now+1200000,active)>0);
            assert(!strcmp(reply,agent_reply) && !agent.active && h->active && streaming && client.active);
        }
        if (mode==NO_HEADERS || (mode==SLOW_PCM && h->header_calls++<51)) {
            now+=h->timeout*1000;
            return -ESP_ERR_HTTP_EAGAIN;
        }
        if (mode==STALLED) {
            assert(++h->header_calls<=6);
            now+=h->timeout*1000;
            return -ESP_ERR_HTTP_EAGAIN;
        }
        if (mode==CANCEL_HEADER) running=false;
        if ((mode==RETRY_POLL || mode==CANCEL_HEADER) && !h->header_calls++) {
            now+=h->timeout*1000;
            return -ESP_ERR_HTTP_EAGAIN;
        }
    } else assert(!h->post || h->written == sizeof(samples));
    if (previewing) return sizeof preview + 4096;
    if (mode == TIMEOUT) now += 5100000;
    if (mode == LENGTH) return -1;
    if (mode == CHUNKED) return 0;
    if (mode == INVALID) return INT64_MAX;
    if (h->reply) return (int64_t)strlen(h->reply);
    if (h->post) return 14;
    return 4;
}
int esp_http_client_get_status_code(esp_http_client_handle_t h)
{
    assert(h->active);
    if (h==&agent && study_status) return study_status;
    return mode == REVOKED ? 404 : mode == STATUS ? 307 : 200;
}
int esp_http_client_read(esp_http_client_handle_t h, char *dst, int len)
{
    assert(len > 0 && h->active);
    if (mode == BODY) return -1;
    if (h->reply) {
        assert(running && h->timeout>0 && h->timeout<=220);
        if (mode==NO_PCM || (mode==SLOW_PCM && ++h->read_calls%6)) {
            now+=h->timeout*1000;
            return -ESP_ERR_HTTP_EAGAIN;
        }
        if (mode==OVERREAD) return len+1;
        if (mode==CANCEL_READ) running=false;
        if ((mode==RETRY_POLL || mode==CANCEL_READ) && !h->read_calls++) {
            now+=h->timeout*1000;
            return -ESP_ERR_HTTP_EAGAIN;
        }
        if ((mode==TRUNCATE && h->got) || !h->reply[h->got]) return 0;
        *dst=h->reply[h->got++];
        if (mode==NUL_BODY && h->got==2) *dst=0;
        if (mode==LATE && !h->reply[h->got]) now+=1300000;
        if (mode==CANCEL_LAST && !h->reply[h->got]) running=false;
        return 1;
    }
    if (h->post) {
        if (mode==TRUNCATE || h->got>=14) return 0;
        *dst=(mode==SHORT ? "bad-message!!!" : "{\"saved\":true}")[h->got++];
        return 1;
    }
    if (previewing) {
        assert(h->got<(int)sizeof preview);
        *dst=(char)preview[h->got++];
        return 1;
    }
    if (mode == TRUNCATE || h->got == 4) return 0;
    if (mode == SHORT && h->got > 1) return 0;
    *dst = "2 15"[h->got++];
    return 1;
}
bool esp_http_client_is_complete_data_received(esp_http_client_handle_t h)
{
    if (h->reply) return mode!=SHORT && h->got==(int)strlen(h->reply);
    return h->got == (h->post ? 14 : 4);
}
int esp_http_client_cleanup(esp_http_client_handle_t h)
{
    assert(h->active);
    h->active = false;
    return ESP_OK;
}

static bool accepted, start_playback;
static size_t received;
static bool consume(const void *data,size_t len)
{
    assert(!memcmp(data,&"2 15"[received],len));
    received+=len;
    if (start_playback && received==1) assert(app_link_open(6));
    return accepted;
}

static void pause_cycle(bool live)
{
    unsigned changes = wifi_changes;
    bool playing = link_playing();
    app_link_stream_pause(true);
    app_link_stream_pause(true);
    assert(!streaming && playing == link_playing());
    app_link_stream_pause(false);
    app_link_stream_pause(false);
    assert(streaming == live && playing == link_playing());
    assert(wifi_changes == changes + (live ? 2u : 0u));
}

static void test_sync(void)
{
    char data[5]={0};
    assert(link_download("/sync",data,4)==4 && !strcmp(data,"2 15"));
    assert(!link_fetch("/sync/2/a",4,consume));
    assert(link_card_download("/play/2",data,4)<0);
    assert(app_link_open(6) && link_playing() && !link_video_busy());
    unsigned before_cards=audio_headers;
    assert(link_card_download("/audio/6/a",data,4)==4);
    assert(audio_headers==before_cards+1);
    assert(link_card_download("/recordings/b/info",data,4)==4);
    assert(audio_headers==before_cards+2);
    assert(link_download("/sync",data,4)<0);
    app_link_close();
    unsigned char buf[sizeof preview];
    previewing=true;
    assert(!link_preview("/play/1",buf,sizeof buf));
    assert(!link_preview("/sync/2/a",buf,sizeof buf-1));
    assert(link_preview("/sync/2/a",buf,sizeof buf)==sizeof buf);
    assert(!memcmp(preview,buf,sizeof buf) && !client.active);
    mode=BODY;
    assert(!link_preview("/sync/2/a",buf,sizeof buf) && !client.active);
    mode=GOOD;
    previewing=false;
    received=0;accepted=true;
    assert(!link_fetch("/play/1",4,consume));
    assert(!link_fetch("/sync/2/a",5,consume));
    assert(link_fetch("/sync/2/a",4,consume) && received==4);
    // A media request can arrive after a long sync download already began.
    received=0;
    start_playback=true;
    assert(!link_fetch("/sync/2/a",4,consume));
    assert(received==1 && !client.active && link_playing());
    assert(link_download("/sync",data,4)==-1 && !client.active);
    app_link_close();
    start_playback=false;
    assert(link_download("/sync",data,3)==-1 && !client.active);
    for (mode=OOM; mode<=CHUNKED; mode++) {
        if (mode==WRITE || mode==TIMEOUT) continue;
        assert(link_download("/sync",data,4)==-1 && !client.active);
    }
    connected=false;
    assert(link_download("/sync",data,4)==-1 && !app_link_open(123));
    assert(app_link_open(6) && !buffered);
    pause_cycle(false);
    assert(app_link_read(data,1)==1 && data[0]=='a');
    app_link_close();
    assert(app_link_open(7) && buffered && !client.active && link_playing());
    assert(app_link_read(data,1)==1 && data[0]=='a');
    app_link_close();
    assert(!buffered && !disk && !link_playing());
    mode=OOM;
    assert(app_link_open(7) && !buffered && disk);
    assert(app_link_read(data,1)==1 && data[0]=='a');
    app_link_close();
    mode=GOOD;
    assert(app_link_open(0x60000001) && app_link_read(data,1)==1 && data[0]=='b');
    pause_cycle(false);
    app_link_close();
    connected=true;
}

static unsigned copied;
void media_capture_begin(unsigned clip,const char *asset,size_t size)
{
    assert((clip==7 || clip==123) && size==4 && !strcmp(asset,"0123456789abcdef0123456789abcdef"));
    copied=0;
}
void media_capture_write(const void *src,size_t size)
{
    assert(streaming && src && size==1);
    copied++;
}
void media_capture_end(bool eof) { if (eof) assert(copied==4); copied=0; }
unsigned media_audio_tile(unsigned clip) { return clip==6 ? APP_MUSIC : 0; }
bool media_prefer_stream(unsigned clip) { return connected && clip==7; }
bool media_cached_open(unsigned clip) { assert(!streaming); disk=clip==7; return clip==6 || disk; }
bool media_cached_needs_prefetch(void) { return disk; }
unsigned media_cached_seek_music(unsigned start_ms)
{
    assert(!buffered && !client.active && !streaming && start_ms==164);
    return disk ? 0 : 150;
}
int media_cached_read(void *data,size_t n) { (void)n; *(char*)data='a'; return 1; }
void media_cached_close(void) { assert(!buffered); disk=false; }
bool reply_open(unsigned clip) { return clip==0x60000001; }
int reply_read(void *data,size_t n) { (void)n; *(char*)data='b'; return 1; }
void reply_close(void) {}

static int (*receive_data)(void *, size_t);
bool stream_buffer_start_local(int (*receive)(void *, size_t))
{
    assert(disk && !buffered && !client.active && receive == media_cached_read);
    if (mode==OOM) return false;
    receive_data=receive;
    buffered=true;
    return true;
}
bool stream_buffer_start(int (*receive)(void *, size_t))
{
    assert(!buffered && client.active && receive);
    if (mode==TRUNCATE) return false;
    receive_data=receive;
    buffered=true;
    return true;
}
void stream_buffer_stop(void) { assert(buffered && (client.active || disk)); buffered=false; }
int stream_buffer_read(void *dst,size_t size)
{
    assert(buffered && (client.active || disk));
    return receive_data(dst,size);
}

static void test_resume(void)
{
    unsigned skipped=777;
    char byte;
    assert(!app_link_open_music(6,164,NULL));
    assert(!app_link_open_music(0x60000001,164,&skipped) && !skipped);
    assert(app_link_open_music(6,164,&skipped) && skipped==150 && link_playing());
    assert(!app_link_open_music(6,164,&skipped) && !skipped);
    assert(app_link_read(&byte,1)==1 && byte=='a');
    app_link_close();
    assert(app_link_open_music(6,0,&skipped) && !skipped);
    app_link_close();
    connected=false;
    skipped=777;
    assert(app_link_open_music(7,164,&skipped) && !skipped && buffered && disk);
    assert(app_link_read(&byte,1)==1 && byte=='a');
    app_link_close();
    assert(!app_link_open_music(123,164,&skipped) && !skipped && !link_playing());
    connected=true;
    mode=GOOD;
    skipped=777;
    assert(app_link_open_music(123,164,&skipped) && !skipped && buffered && streaming);
    assert(app_link_read(&byte,1)==1 && byte=='2');
    app_link_close();
    assert(!buffered && !streaming && !link_playing());
}

static void test_read(void)
{
    char data[8] = {0};
    assert(!app_link_open(UINT_MAX));
    assert(!app_link_open(0));
    assert(app_link_read(data, 1) == -1);
    mode = GOOD;
    assert(app_link_open(7) && client.active && buffered && !disk && streaming);
    pause_cycle(true);
    assert(app_link_read(data,1)==1 && data[0]=='2');
    app_link_close();
    // A successful response header need not mean a playable first packet.
    mode=BODY;
    assert(app_link_open(7) && buffered && !disk);
    assert(app_link_read(data,1)==1 && data[0]=='a' && disk && !client.active && link_playing());
    pause_cycle(false);
    app_link_close();
    mode=TRUNCATE;
    assert(app_link_open(7) && !buffered && client.active);
    pause_cycle(true);
    assert(app_link_read(data,1)==1 && data[0]=='a' && disk);
    app_link_close();
    mode=GOOD;
    assert(app_link_open(7) && app_link_read(data,1)==1 && data[0]=='2');
    mode=BODY;
    assert(app_link_read(data,1)==-1 && !disk && client.active);
    app_link_close();
    mode=GOOD;
    assert(app_link_open(7) && streaming);
    app_link_stream_pause(true);
    assert(!streaming && client.active);
    app_link_close();
    pause_cycle(false);
    assert(!streaming);
    mode=BODY;
    assert(app_link_open(123) && app_link_read(data,1)==-1 && !disk && !streaming);
    app_link_close();
    mode = TLS;
    assert(app_link_open(7) && !client.active && buffered && disk);
    assert(app_link_read(data,1)==1 && data[0]=='a');
    app_link_close();
    assert(!app_link_open(123) && !client.active && !streaming);
    mode = REVOKED;
    assert(!app_link_open(7) && !client.active && !disk && !link_playing());
    mode = STATUS;
    assert(!app_link_open(123) && !client.active && !streaming);
    mode = GOOD;
    assert(app_link_open(123));
    for (int i = 0; i < 4; i++) assert(app_link_read(data+i, 4) == 1);
    assert(copied==4 && !app_link_read(data,1));
    app_link_close();
    mode = CHUNKED;
    assert(app_link_open(123) && client.active && buffered && link_playing());
    assert(!app_link_open(123));
    assert(app_link_read(NULL, 1) < 0 && app_link_read(data, 0) < 0);
    for (int i = 0; i < 4; i++) assert(app_link_read(data+i, 4) == 1);
    assert(!strcmp(data, "2 15") && !app_link_read(data, 1) && !streaming);
    pause_cycle(false);
    app_link_close();
    app_link_close();
    assert(!client.active && !buffered && !link_playing());
    mode = TRUNCATE;
    assert(app_link_open(123) && app_link_read(data, 1) == -1);
    mode = BODY;
    assert(app_link_read(data, 1) == -1);
    app_link_close();
}

static void test_dialogue_inputs(void)
{
    char out[64]="stale";
    assert(link_agent_enabled());
    assert(link_dialogue_post(DIALOGUE_PREVIEW,NULL,2,out,sizeof out,now+1200000,active)<=0 && !*out);
    assert(link_dialogue_post(DIALOGUE_PREVIEW,pcm,0,out,sizeof out,now+1200000,active)<=0);
    assert(link_dialogue_post(DIALOGUE_PREVIEW,pcm,3,out,sizeof out,now+1200000,active)<=0);
    assert(link_dialogue_post(DIALOGUE_PREVIEW,pcm,160002,out,sizeof out,now+1200000,active)<=0);
    assert(link_dialogue_post(DIALOGUE_AGENT,json,4097,out,sizeof out,now+1200000,active)<=0);
    assert(link_dialogue_post(DIALOGUE_AGENT,json,2,NULL,5,now+1200000,active)<=0);
    assert(link_dialogue_post(DIALOGUE_AGENT,json,2,out,0,now+1200000,active)<=0);
    assert(link_dialogue_post(DIALOGUE_AGENT,json,2,out,1,now+1200000,active)<=0 && !*out);
    assert(link_dialogue_post(DIALOGUE_AGENT,json,2,out,sizeof out,INT64_MIN,active)<=0);
    running=false;
    assert(link_dialogue_post(DIALOGUE_AGENT,json,2,out,sizeof out,now+1200000,active)<=0);
    running=true;
    authorized=false;
    assert(!link_agent_enabled() && link_dialogue_post(DIALOGUE_PREVIEW,pcm,2,out,sizeof out,now+1200000,active)<=0);
    authorized=true;
    connected=false;
    assert(link_agent_enabled() && link_dialogue_post(DIALOGUE_PREVIEW,pcm,2,out,sizeof out,now+1200000,active)<=0);
    connected=true;
    assert(!voice_opens);
}

static void test_dialogue(void)
{
    test_dialogue_inputs();
    char out[64];
    int n=link_dialogue_post(DIALOGUE_AGENT,json,sizeof json,out,strlen(agent_reply)+1,now+1200000,NULL);
    assert(n==(int)strlen(agent_reply) && !strcmp(out,agent_reply) && !agent.active);
    assert(link_dialogue_post(DIALOGUE_AGENT,json,2,out,strlen(agent_reply),now+1200000,active)<=0);
    assert(!*out && !agent.active);
    for (mode=OOM;mode<=CANCEL_LAST;mode++) {
        strcpy(out,"stale");
        int before=voice_opens;
        int64_t started=now;
        assert(link_dialogue_post(DIALOGUE_PREVIEW,pcm,sizeof pcm,out,sizeof out,now+1200000,active)<=0);
        assert(!partial.active && !*out && voice_opens==before+1);
        if (mode==STALLED) assert(now-started==1200000 && partial.header_calls==6);
        running=true;
    }
    mode=RETRY_POLL;
    int before=voice_opens;
    n=link_dialogue_post(DIALOGUE_PREVIEW,pcm,sizeof pcm,out,sizeof out,now+1200000,active);
    assert(n==(int)strlen(partial_reply) && !strcmp(out,partial_reply));
    assert(voice_opens==before+1 && partial.header_calls==2 && partial.read_calls>1);
    assert(!final_headers);
    mode=GOOD;
    n=link_dialogue_post(DIALOGUE_FINAL,pcm,2,out,sizeof out,now+1200000,active);
    assert(n==(int)strlen(partial_reply) && final_headers==1);
    mode=UPLOAD_GAP;
    before=voice_opens;
    assert(link_dialogue_post(DIALOGUE_PREVIEW,pcm,4096,out,sizeof out,now+1200000,active)<0);
    assert(link_dialogue_post(DIALOGUE_FINAL,pcm,4096,out,sizeof out,now+1200000,active)>0);
    assert(voice_opens==before+2 && final_headers==2 && !partial.active);
    mode=GOOD;
    assert(app_link_open(123) && streaming);
    mode=OVERLAP;
    n=link_dialogue_post(DIALOGUE_PREVIEW,pcm,2,out,sizeof out,now+1200000,active);
    assert(n==(int)strlen(partial_reply) && !strcmp(out,partial_reply) && !partial.active);
    assert(streaming && client.active && link_playing());
    app_link_close();
    mode=GOOD;
}

static void test_speech_progress(void)
{
    int opened=voice_opens;
    agent_reply="okay";
    volc_output_t out={0};
    mode=SLOW_PCM;
    int64_t start=now;
    assert(link_speak(json,start+30000000,active,&out) && out.bytes==4);
    assert(now-start>13500000 && voice_opens==++opened && !agent.active);
    free(out.pcm);

    // Progress cannot renew the hard deadline. Stalls use shorter idle windows.
    out=(volc_output_t){0};
    start=now;
    assert(!link_speak(json,start+14000000,active,&out));
    assert(now-start==14000000 && voice_opens==++opened && !agent.active);
    free(out.pcm);
    out=(volc_output_t){0};
    mode=NO_HEADERS;
    start=now;
    assert(!link_speak(json,start+30000000,active,&out));
    assert(now-start==12000000 && voice_opens==++opened && !agent.active && !out.pcm);
    mode=NO_PCM;
    start=now;
    assert(!link_speak(json,start+30000000,active,&out));
    assert(now-start==3000000 && voice_opens==++opened && !agent.active && !out.bytes);
    free(out.pcm);
}

static void test_learning(void)
{
    char data[4];
    assert(link_download("/learn/deck",data,sizeof data)==4 && !memcmp(data,"2 15",4));
    assert(link_download("/learn/deck/other",data,sizeof data)==-1);
    assert(link_download("/recordings/permission",data,sizeof data)==4);
    assert(link_download("/recordings/permission/other",data,sizeof data)==-1);
    assert(!link_upload_learning(NULL,2) && !link_upload_learning(json,0));
    assert(!link_upload_learning(json,513));
    assert(link_upload_learning(json,2)==200 && !agent.active);
    study_reply="";
    study_status=400;
    assert(link_upload_learning(json,2)==400);
    study_status=409;
    assert(link_upload_learning(json,2)==409);
    mode=LENGTH; // no completed response headers
    assert(!link_upload_learning(json,2));
    mode=WRITE;
    assert(!link_upload_learning(json,2));
    mode=GOOD;
    study_reply="ok";
    int retryable[]={401,403,404,408,413,429,500,503};
    for (unsigned i=0;i<sizeof retryable/sizeof retryable[0];i++) {
        study_status=retryable[i];
        assert(!link_upload_learning(json,2) && !agent.active);
    }
    study_status=0;
    study_reply="OK";
    assert(!link_upload_learning(json,2));
    study_reply="ok ";
    assert(!link_upload_learning(json,2));
    study_reply="ok";
    for (mode=OOM;mode<=CHUNKED;mode++) {
        assert(!link_upload_learning(json,2) && !agent.active);
    }
    mode=GOOD;
    authorized=false;
    assert(!link_upload_learning(json,2));
    authorized=true;
    assert(app_link_open(6));
    assert(!link_upload_learning(json,2) && link_download("/learn/deck",data,sizeof data)<0);
    app_link_close();
}

int main(void)
{
    test_learning();
#ifdef MEDIA_ONLY_TEST
    assert(!link_agent_enabled());
    return 0;
#endif
    test_dialogue();
    test_speech_progress();
    mode=GOOD;
    agent_reply="ab";
    volc_output_t out={0};
    assert(link_speak(json,now+1200000,active,&out) && out.bytes==2);
    free(out.pcm);
    out=(volc_output_t){0};
    agent_reply="odd";
    assert(!link_speak(json,now+1200000,active,&out));
    agent_reply="okay";
    mode=NUL_BODY;
    assert(link_speak(json,now+1200000,active,&out) && !out.pcm[1]);
    free(out.pcm);
    out=(volc_output_t){0};
    mode=SHORT;
    assert(!link_speak(json,now+1200000,active,&out));
    free(out.pcm);
    mode=GOOD;
    const char *id="0123456789abcdef0123456789abcdef";
    assert(!link_upload_recording("../bad",samples,sizeof samples));
    assert(!link_upload_recording(id,samples,1));
    assert(!link_upload_recording(id,samples,640002));
    assert(!link_upload_recording(id,NULL,2));
    assert(link_upload_recording(id,samples,sizeof samples) && !client.active);
    for (mode=OOM;mode<=CHUNKED;mode++) {
        if (mode==TIMEOUT) continue;
        assert(!link_upload_recording(id,samples,sizeof samples) && !client.active);
    }
    mode=GOOD;
    connected=false;
    assert(!link_upload_recording(id,samples,sizeof samples));
    connected=true;
    test_sync();
    assert(!streaming);
    test_resume();
    test_read();
    assert(!streaming);
    return 0;
}
