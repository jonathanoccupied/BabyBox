// SPDX-License-Identifier: Apache-2.0
#include "volc_voice.h"
#include "test_volc_sdk.h"
#include "cJSON.h"
#include <assert.h>
#include <resolv.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct client {
    esp_http_client_config_t cfg;
    char secret[1024], resource[64], sequence[16], id[40], mime[64];
    char body[214000];
    int length, sent, read;
};
static struct client mock;
static const char *response;
static char *api_status = "20000000";
static bool active, chunked, truncated;
static int status = 200;
static int retry_headers, retry_data, timeout_ms;
static bool cancelled, cancel_at_header, cancel_at_data;
static bool turn_active(void) { return !cancelled; }
static int64_t clock_us, header_delay;
enum failure { NONE, INIT, HEADER, OPEN, TIMEOUT, WRITE, READ, LATE, MEMORY, EMBEDDED_NUL };
static enum failure failure;

void *heap_caps_malloc(size_t bytes, uint32_t caps)
{
    assert(caps == (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    return failure == MEMORY ? NULL : malloc(bytes);
}
void esp_fill_random(void *buf, size_t len) { memset(buf, 0xab, len); }
int64_t esp_timer_get_time(void) { return clock_us; }
int esp_crt_bundle_attach(void *p) { (void)p; return ESP_OK; }
void mbedtls_platform_zeroize(void *p, size_t len) { memset(p, 0, len); }
int mbedtls_base64_encode(unsigned char *dst, size_t size, size_t *out, const unsigned char *in, size_t len)
{
    int n = b64_ntop(in, len, (char *)dst, size);
    *out = n > 0 ? (size_t)n : 0;
    return n < 0 ? -1 : 0;
}
int mbedtls_base64_decode(unsigned char *dst, size_t size, size_t *out, const unsigned char *in, size_t len)
{
    assert(strlen((const char *)in) == len);
    int n = b64_pton((const char *)in, dst, size);
    *out = n > 0 ? (size_t)n : 0;
    return n < 0 ? -1 : 0;
}
esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t *config)
{
    assert(!active && config->method == HTTP_METHOD_POST && config->disable_auto_redirect);
    assert(config->max_authorization_retries == -1 && !config->skip_cert_common_name_check);
    assert(config->crt_bundle_attach == esp_crt_bundle_attach && config->timeout_ms > 0);
    if (failure == INIT) return NULL;
    active = true;
    memset(&mock, 0, sizeof(mock));
    mock.cfg = *config;
    return &mock;
}
int esp_http_client_set_header(struct client *h, const char *k, const char *v)
{
    if (failure == HEADER) return -1;
    if (!strcmp(k, "X-Api-Key")) {
        assert(!strcmp(v, "demo"));
        strcpy(h->secret, v);
    } else if (!strcmp(k, "Authorization")) {
        assert(!strcmp(v, "Bearer demo"));
        strcpy(h->secret, v);
    } else if (!strcmp(k, "X-Api-Resource-Id")) strcpy(h->resource, v);
    else if (!strcmp(k, "X-Api-Sequence")) strcpy(h->sequence, v);
    else if (!strcmp(k, "X-Api-Request-Id")) strcpy(h->id, v);
    else if (!strcmp(k, "Content-Type")) strcpy(h->mime, v);
    return 0;
}
int esp_http_client_get_header(struct client *h, const char *key, char **v)
{
    assert(!strcmp(key, "Authorization") || !strcmp(key, "X-Api-Key"));
    *v = h->secret;
    return 0;
}
int esp_http_client_set_timeout_ms(struct client *h, int ms)
{
    assert(h && ms > 0 && ms <= 30000);
    timeout_ms=ms;
    return failure == TIMEOUT ? -1 : 0;
}
int esp_http_client_open(struct client *h, int length)
{
    assert(length > 0 && length < (int)sizeof(h->body));
    assert(h->secret[0] && !strcmp(h->mime, "application/json"));
    h->length = length;
    return failure == OPEN ? -1 : 0;
}
int esp_http_client_write(struct client *h, const char *src, int len)
{
    if (failure == WRITE) return 0;
    if (len > 231) len = 231;
    assert(h->sent + len <= h->length);
    memcpy(h->body + h->sent, src, len);
    h->sent += len;
    return len;
}
int64_t esp_http_client_fetch_headers(struct client *h)
{
    assert(h->length == h->sent);
    if (retry_headers>0) {
        assert(timeout_ms<=250);
        retry_headers--;
        clock_us+=timeout_ms*1000;
        cancelled=cancel_at_header;
        return -ESP_ERR_HTTP_EAGAIN;
    }
    clock_us += header_delay;
    if (h->cfg.event_handler && api_status) {
        esp_http_client_event_t event = {HTTP_EVENT_ON_HEADER, h->cfg.user_data,
                                         "x-API-status-code", api_status};
        h->cfg.event_handler(&event);
    }
    return chunked ? 0 : (int64_t)strlen(response);
}
int esp_http_client_get_status_code(struct client *h) { (void)h; return status; }
int esp_http_client_read(struct client *h, char *dst, int len)
{
    if (retry_data>0) {
        assert(timeout_ms<=250);
        retry_data--;
        clock_us+=timeout_ms*1000;
        cancelled=cancel_at_data;
        return -ESP_ERR_HTTP_EAGAIN;
    }
    if (failure == READ) return -1;
    if (failure == LATE) clock_us += 60000000;
    int left = (int)strlen(response) - h->read;
    if (len > left) len = left;
    if (len > 7 && left < 4096) len = 7;
    memcpy(dst, response + h->read, len);
    if (failure == EMBEDDED_NUL && len) dst[0] = '\0';
    h->read += len;
    return len;
}
bool esp_http_client_is_complete_data_received(struct client *h)
{
    return !truncated && h->read == (int)strlen(response);
}
int esp_http_client_cleanup(struct client *h)
{
    assert(active && !*h->secret);
    active = false;
    return 0;
}

static void test_asr(void)
{
    static int16_t pcm[80000] = {0x1234, -2};
    char text[32];
    response = "{\"result\":{\"text\":\"我要看小火车\"}}";
    assert(volc_asr(INT64_MAX, "demo", pcm, 80000, text, sizeof(text)));
    assert(!strcmp(text, "我要看小火车"));
    assert(!strcmp(mock.cfg.url, "https://openspeech.bytedance.com/api/v3/auc/bigmodel/recognize/flash"));
    assert(!strcmp(mock.resource, "volc.bigasr.auc_turbo") && !strcmp(mock.sequence, "-1"));
    assert(strlen(mock.id) == 36 && mock.id[14] == '4');
    cJSON *root = cJSON_Parse(mock.body);
    assert(root);
    assert(!strcmp(cJSON_GetObjectItem(cJSON_GetObjectItem(root,"user"),"uid")->valuestring, "xiaote"));
    const cJSON *request = cJSON_GetObjectItem(root, "request");
    assert(cJSON_IsTrue(cJSON_GetObjectItem(request, "enable_itn")));
    assert(!strcmp(cJSON_GetObjectItem(request, "model_name")->valuestring, "bigmodel"));
    const char *encoded = cJSON_GetObjectItem(cJSON_GetObjectItem(root,"audio"),"data")->valuestring;
    static unsigned char wave[160050];
    assert(b64_pton(encoded, wave, sizeof(wave)) == 160044);
    assert(!memcmp(wave,"RIFF",4) && !memcmp(wave+8,"WAVEfmt ",8));
    assert(!memcmp(wave+20,"\1\0\1\0\200\76\0\0\0\175\0\0\2\0\20\0data",20));
    assert(!memcmp(wave+44, pcm, sizeof(pcm)));
    cJSON_Delete(root);
    assert(!volc_asr(INT64_MAX, "demo", pcm, 1, text, 2) && !text[0]);
    assert(!volc_asr(INT64_MAX, "demo", pcm, 0, text, sizeof(text)));
    assert(!volc_asr(INT64_MAX, "demo", pcm, 80001, text, sizeof(text)));
    assert(!volc_asr(INT64_MAX, "demo", pcm, 1, NULL, 0));
    api_status = " 20000000\t";
    assert(volc_asr(INT64_MAX, "demo",pcm,1,text,sizeof(text)));
    api_status = "20000003";
    response = "";
    assert(volc_asr_result(INT64_MAX,"demo",pcm,1,text,sizeof text)==ASR_EMPTY && !*text);
    status = 503;
    assert(volc_asr_result(INT64_MAX,"demo",pcm,1,text,sizeof text)==ASR_FAILED);
    status = 200;
    api_status = "20000000";
    response = "{\"result\":{\"text\":\"\"}}";
    assert(volc_asr_result(INT64_MAX,"demo",pcm,1,text,sizeof text)==ASR_EMPTY);
    response = "{\"result\":{}}";
    assert(volc_asr_result(INT64_MAX,"demo",pcm,1,text,sizeof text)==ASR_EMPTY);
    response = "{\"result\":{\"text\":false}}";
    assert(volc_asr_result(INT64_MAX,"demo",pcm,1,text,sizeof text)==ASR_FAILED);
    response = "bad";
    assert(volc_asr_result(INT64_MAX,"demo",pcm,1,text,sizeof text)==ASR_FAILED);
    response = "{\"result\":{\"text\":\"hi\"}}";
    api_status = "200000001";
    assert(!volc_asr(INT64_MAX, "demo",pcm,1,text,sizeof(text)));
    api_status = "20000000X";
    assert(!volc_asr(INT64_MAX, "demo",pcm,1,text,sizeof(text)));
    api_status = NULL;
    assert(!volc_asr(INT64_MAX, "demo",pcm,1,text,sizeof(text)));
    api_status = "40000000";
    assert(!volc_asr(INT64_MAX, "demo",pcm,1,text,sizeof(text)));
    api_status = "20000000";
    response = "{\"result\":{}}";
    assert(!volc_asr(INT64_MAX, "demo",pcm,1,text,sizeof(text)));
    response = "{\"result\":{\"text\":\"小特\\u0000播放\"}}";
    assert(!volc_asr(INT64_MAX, "demo",pcm,1,text,sizeof(text)) && !*text);
    assert(!volc_asr(INT64_MAX, NULL,pcm,1,text,sizeof(text)));
    assert(!volc_asr(INT64_MAX, "demo",NULL,1,text,sizeof(text)));
    failure = MEMORY;
    assert(!volc_asr(INT64_MAX, "demo",pcm,1,text,sizeof(text)));
    failure = NONE;
}

static size_t progress;
static bool stop_synthesis;
static bool count_pcm(void *context)
{
    volc_output_t *output=context;
    assert(output->bytes>progress && output->pcm);
    progress=output->bytes;
    if (progress==2) {
        assert(mock.read<(int)strlen(response));
        assert(!memcmp(output->pcm,"\1\2",2));
    }
    return !stop_synthesis;
}

static void test_stream(void)
{
    for (int i=0;i<4;i++) {
        progress=0;
        stop_synthesis=i==1;
        chunked=i!=3;
        response=i==2 ? "{\"code\":0,\"data\":\"AQI=\"}\n{\"code\":1}" :
            "{\"code\":0,\"data\":\"AQI=\"}\n{\"code\":0,\"data\":\"AwQ=\"}\r\n{\"code\":20000000}";
        volc_output_t output={.progress=count_pcm,.context=&output};
        bool ok=volc_tts_stream(INT64_MAX,"demo","你好",&output);
        assert(ok==(i==0 || i==3));
        assert(!active && output.bytes==progress && progress==(ok?4:2));
        assert(!memcmp(output.pcm,"\1\2\3\4",progress)); // prefix stays owned by the caller even on failure
        free(output.pcm);
    }
    static char split[20000];
    memset(split,' ',sizeof(split));
    strcpy(split+12019,"{\"code\":0,\"data\":\"AQI=\"}\n{\"code\":20000000}");
    response=split;
    size_t n=0;
    uint8_t *pcm=volc_tts(INT64_MAX,"demo","好",&n);
    assert(pcm && n==2 && !memcmp(pcm,"\1\2",2));
    free(pcm);
}

static void test_tts(void)
{
    size_t n = 55;
    chunked = true;
    api_status = NULL;
    response = " \r\n{\"code\":0,\"data\":\"AQI=\"}\n{\"code\":0,\"data\":\"AwQ=\"}\r\n{\"code\":20000000}";
    uint8_t *speech = volc_tts(INT64_MAX, "demo", "小特说\"你好\"\n", &n);
    assert(speech && n == 4 && !memcmp(speech,"\1\2\3\4",4));
    free(speech);
    assert(!strcmp(mock.cfg.url, "https://openspeech.bytedance.com/api/v3/tts/unidirectional"));
    assert(!strcmp(mock.resource,"seed-icl-2.0") && !mock.sequence[0]);
    cJSON *root = cJSON_Parse(mock.body);
    const cJSON *params = cJSON_GetObjectItem(root,"req_params");
    assert(!strcmp(cJSON_GetObjectItem(params, "speaker")->valuestring,"zh_female_vv_uranus_bigtts"));
    assert(!strcmp(cJSON_GetObjectItem(params, "text")->valuestring,"小特说\"你好\"\n"));
    assert(!strcmp(cJSON_GetObjectItem(params, "model")->valuestring,"seed-tts-2.0-standard"));
    const cJSON *audio = cJSON_GetObjectItem(params, "audio_params");
    assert(!strcmp(cJSON_GetObjectItem(audio, "format")->valuestring,"pcm"));
    assert(cJSON_GetObjectItem(audio, "sample_rate")->valueint == 16000);
    assert(cJSON_GetObjectItem(audio, "speech_rate")->valueint == -5);
    cJSON_Delete(root);
    const char *bad[] = {"", "junk", "{\"code\":1}", "{\"code\":20000000}",
        "{\"code\":0,\"data\":\"AQI=\"}", "{\"code\":0,\"data\":\"AQ==\"}\n{\"code\":20000000}",
        "{\"code\":0,\"data\":\"?!!\"}\n{\"code\":20000000}", "{\"code\":false}",
        "{\"code\":0,\"data\":false}", "{\"code\":0,\"data\":\"!!!!\"}\n{\"code\":20000000}",
        "{\"code\":0,\"data\":\"A  QI=  \"}\n{\"code\":20000000}"};
    for (size_t i=0; i<sizeof(bad)/sizeof(*bad); i++) {
        response=bad[i];
        assert(!volc_tts(INT64_MAX, "demo","你好",&n) && n==0);
    }
    assert(!volc_tts(INT64_MAX, "demo","", &n));
    assert(!volc_tts(INT64_MAX, "demo","你好", NULL));
    assert(!volc_tts(INT64_MAX, NULL,"你好", &n));
    assert(!volc_tts(INT64_MAX, "demo",NULL, &n));
    failure = MEMORY;
    assert(!volc_tts(INT64_MAX, "demo","你好", &n));
    failure = NONE;
    char long_text[1202];
    memset(long_text, 'x', sizeof(long_text)-1);
    long_text[sizeof(long_text)-1] = 0;
    assert(!volc_tts(INT64_MAX, "demo",long_text,&n));
}

static void interruption_tests(void)
{
    volc_on_turn_active(turn_active);
    response="{}";
    retry_headers=2;
    retry_data=2;
    char *ok=volc_chat(INT64_MAX,"demo","{}");
    assert(ok && !active && !retry_headers && !retry_data);
    free(ok);
    cancel_at_header=true;
    retry_headers=1;
    int64_t start=clock_us;
    assert(!volc_chat(INT64_MAX,"demo","{}") && !active && cancelled);
    assert(clock_us-start<=250000);
    cancelled=cancel_at_header=false;
    retry_data=1;
    cancel_at_data=true;
    size_t n=99;
    start=clock_us;
    assert(!volc_tts(INT64_MAX,"demo","你好",&n) && !active && cancelled && !n);
    assert(clock_us-start<=250000);
    cancelled=cancel_at_data=false;
    volc_on_turn_active(NULL);
}

static void test_chat(void)
{
    response = "{\"choices\":[]}";
    char *json = volc_chat(INT64_MAX, "demo","{\"stream\":false}");
    assert(json && !strcmp(json,response));
    assert(!strcmp(mock.cfg.url, "https://ark.cn-beijing.volces.com/api/v3/chat/completions"));
    assert(!strcmp(mock.body,"{\"stream\":false}"));
    free(json);
    // TLS setup and the model can take more than a third of a turn on device.
    header_delay=3400000;
    json=volc_chat(clock_us+6700000,"demo","{}");
    assert(json && !strcmp(json,response));
    free(json);
    assert(!volc_chat(clock_us+2000000,"demo","{}"));
    assert(!volc_chat(clock_us,"demo","{}"));
    header_delay=0;
    assert(!volc_chat(INT64_MAX, "", "{}") && !volc_chat(INT64_MAX, NULL, "{}") && !volc_chat(INT64_MAX, "demo\n", "{}"));
    assert(!volc_chat(INT64_MAX, "demo", NULL));
    status=302;
    assert(!volc_chat(INT64_MAX, "demo", "{}"));
    status=200;
    truncated=true;
    assert(!volc_chat(INT64_MAX, "demo", "{}"));
    truncated=false;
    for(failure=INIT; failure<=EMBEDDED_NUL; failure++) {
        assert(!volc_chat(INT64_MAX, "demo","{}") && !active);
    }
    failure=NONE;
    const char *bad[] = {"}", "{", "{\"a\":\"\\", "[[[[[[[[[[[[[[[[[]]]]]]]]]]]]]]]]]"};
    for (size_t i=0; i<sizeof(bad)/sizeof(*bad); i++) {
        response=bad[i];
        assert(!volc_chat(INT64_MAX, "demo","{}"));
    }
    response="{\"answer\":\"\\\"[]\\\"\"}";
    json=volc_chat(INT64_MAX, "demo","{}");
    assert(json && !strcmp(json,response));
    free(json);
    static char oversized[33000];
    memset(oversized,'a',sizeof(oversized)-1);
    response=oversized;
    assert(!volc_chat(INT64_MAX, "demo","{}"));
    chunked=false;
    assert(!volc_chat(INT64_MAX, "demo","{}"));
    assert(!volc_chat(INT64_MAX, "demo",oversized));
}
int main(void)
{
    test_asr();
    test_tts();
    test_stream();
    test_chat();
    interruption_tests();
    assert(!active);
    puts("volc ASR, TTS and chat passed");
}
