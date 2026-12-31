// SPDX-License-Identifier: Apache-2.0
#include "volc_voice.h"

#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "mbedtls/base64.h"
#include "mbedtls/platform_util.h"
#include "sdkconfig.h"
#ifdef ESP_PLATFORM
#include "esp_log.h"
#endif

#if !CONFIG_MBEDTLS_HAVE_TIME_DATE || !CONFIG_ESP_HTTP_CLIENT_ENABLE_HTTPS || \
    !CONFIG_MBEDTLS_CERTIFICATE_BUNDLE || !CONFIG_MBEDTLS_BASE64_C
#error "Doubao requires HTTPS, verified certificate dates, the ESP CA bundle and base64"
#endif
#if CONFIG_LOG_MAXIMUM_LEVEL > 3
#error "HTTP debug logging can expose credentials and children's speech"
#endif

#define SPEECH_URL "https://openspeech.bytedance.com/api/v3/"
#define CHAT_URL "https://ark.cn-beijing.volces.com/api/v3/chat/completions"
#define PSRAM (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)

typedef enum { ASR, TTS, CHAT } operation_t;
enum {
    MAX_KEY = 512, SAMPLE_RATE = 16000, ASR_LIMIT = 5 * SAMPLE_RATE,
    TTS_TEXT = 1200, MAX_PCM = 20 * 2 * SAMPLE_RATE, WAV_HEADER = 44,
    ASR_LIMIT_BYTES = 16384, CHAT_LIMIT_BYTES = 32768, TTS_LIMIT_BYTES = 1024 * 1024,
    IO_BYTES = 2048, CONNECT_MS = 4500, UUID_CAP = 37,
    PHASE_LIMIT_MS = 5000, INTERRUPT_POLL_MS = 220,
    MAX_DEPTH = 16, API_OK = 20000000, API_SILENCE = 20000003,
};

static bool (*turn_active)(void);

void volc_on_turn_active(bool (*active)(void))
{
    turn_active = active;
}

static void erase_free(void *data, size_t len)
{
    if (data) {
        mbedtls_platform_zeroize(data, len);
        free(data);
    }
}

static bool valid_key(const char *key)
{
    if (!key || !*key) return false;
    for (size_t i = 0; key[i]; i++) {
        if (i >= MAX_KEY || key[i] < '!' || key[i] > '~') return false;
    }
    return true;
}

static void request_id(char id[UUID_CAP])
{
    static const char digits[] = "0123456789abcdef";
    uint8_t random[16];
    esp_fill_random(random, sizeof(random));
    random[6] = (random[6] & 15) | 0x40;
    random[8] = (random[8] & 63) | 0x80;
    for (int i = 0, j = 0; i < 16; i++) {
        if (i == 4 || i == 6 || i == 8 || i == 10) id[j++] = '-';
        id[j++] = digits[random[i] >> 4];
        id[j++] = digits[random[i] & 15];
    }
    id[UUID_CAP - 1] = 0;
}

static esp_err_t receive_header(esp_http_client_event_t *event)
{
    if (event->event_id == HTTP_EVENT_ON_HEADER && event->header_key && event->header_value &&
        !strcasecmp(event->header_key, "X-Api-Status-Code")) {
        const char *v = event->header_value;
        v += strspn(v, " \t");
        unsigned code = 0;
        for (int i = 0; i < 8; i++, v++) {
            if (*v < '0' || *v > '9') {
                code = 0;
                break;
            }
            code = code * 10 + (unsigned)(*v - '0');
        }
        // Keep numeric diagnostics only. Header text may contain private data.
        *(unsigned *)event->user_data = v[strspn(v, " \t")] ? 0 : code;
    }
    return ESP_OK;
}

static esp_http_client_handle_t client_for(operation_t op, unsigned *api_code)
{
    esp_http_client_config_t *cfg = calloc(1, sizeof(*cfg));
    if (!cfg) return NULL;
    cfg->url = op == CHAT ? CHAT_URL : op == ASR ? SPEECH_URL "auc/bigmodel/recognize/flash"
                                                 : SPEECH_URL "tts/unidirectional";
    cfg->method = HTTP_METHOD_POST;
    cfg->transport_type = HTTP_TRANSPORT_OVER_SSL;
    cfg->crt_bundle_attach = esp_crt_bundle_attach;
    cfg->disable_auto_redirect = true;
    cfg->max_authorization_retries = -1;
    cfg->timeout_ms = CONNECT_MS;
    cfg->buffer_size_tx = 1024;
    cfg->buffer_size = IO_BYTES;
    cfg->event_handler = receive_header;
    cfg->user_data = api_code;
    esp_http_client_handle_t h = esp_http_client_init(cfg);
    free(cfg);
    return h;
}

static bool configure(esp_http_client_handle_t h, operation_t op, const char *key)
{
    if (esp_http_client_set_header(h, "Content-Type", "application/json") != ESP_OK) return false;
    if (op == CHAT) {
        const size_t size = sizeof("Bearer ") + strlen(key);
        char *auth = malloc(size);
        if (!auth) return false;
        memcpy(auth, "Bearer ", 7);
        memcpy(auth + 7, key, size - 7);
        bool ok = esp_http_client_set_header(h, "Authorization", auth) == ESP_OK;
        erase_free(auth, size);
        return ok;
    }
    char id[UUID_CAP];
    request_id(id);
    const char *resource = op == ASR ? "volc.bigasr.auc_turbo" : "seed-icl-2.0";
    return esp_http_client_set_header(h, "X-Api-Key", key) == ESP_OK &&
           esp_http_client_set_header(h, "X-Api-Resource-Id", resource) == ESP_OK &&
           esp_http_client_set_header(h, "X-Api-Request-Id", id) == ESP_OK &&
           (op != ASR || esp_http_client_set_header(h, "X-Api-Sequence", "-1") == ESP_OK);
}

static bool time_left(esp_http_client_handle_t h, int64_t deadline, int maximum_ms)
{
    int64_t ms = (deadline - esp_timer_get_time()) / 1000;
    if (ms > maximum_ms) ms = maximum_ms;
    return ms > 0 && (!turn_active || turn_active()) &&
           esp_http_client_set_timeout_ms(h, (int)ms) == ESP_OK;
}

static bool send_body(esp_http_client_handle_t h, const char *body, int64_t deadline)
{
    int left = (int)strlen(body);
    if (esp_http_client_open(h, left) != ESP_OK) return false;
    while (left > 0) {
        if (!time_left(h, deadline, CONNECT_MS)) return false;
        int wanted = left > IO_BYTES ? IO_BYTES : left;
        int n = esp_http_client_write(h, body, wanted);
        if (n <= 0 || n > wanted) return false;
        body += n;
        left -= n;
    }
    return true;
}

// On the pinned IDF, -ESP_ERR_HTTP_EAGAIN means no new data was read
// during this poll. Resume the same response, never resend a POST.
static int64_t fetch_headers(esp_http_client_handle_t h, int64_t deadline)
{
    while (time_left(h, deadline, INTERRUPT_POLL_MS)) {
        int64_t length = esp_http_client_fetch_headers(h);
        if (length != -ESP_ERR_HTTP_EAGAIN) return length;
    }
    return -1;
}

typedef struct {
    volc_output_t *output;
    size_t line, scanned;
    bool done;
} tts_parser_t;

static bool append_line(char *line, uint8_t *pcm, size_t *used, bool *done);

// Decode complete JSON lines as they arrive. The base64 line is larger
// than its decoded samples, so the next HTTP read can never overlap the
// published PCM prefix. Scan a long fragmented line only once.
static bool consume_lines(tts_parser_t *parser, char *data, size_t used, bool eof)
{
    volc_output_t *out = parser->output;
    while (parser->scanned < used || (eof && parser->line < used)) {
        char *end = memchr(data + parser->scanned, '\n', used - parser->scanned);
        if (!end && !eof) {
            parser->scanned = used;
            return true;
        }
        if (!end) end = data + used;
        *end = 0;
        char *line = data + parser->line;
        parser->line = parser->scanned = (size_t)(end - data) + 1;
        line += strspn(line, " \r\t");
        if (!*line) continue;
        size_t before = out->bytes;
        if (parser->done || !append_line(line, out->pcm, &out->bytes, &parser->done)) return false;
        if (out->bytes != before && out->progress && !out->progress(out->context)) return false;
    }
    return !eof || parser->done;
}

static char *receive_body(esp_http_client_handle_t h, int64_t deadline, int64_t length,
                          size_t limit, tts_parser_t *parser)
{
    if (length < 0 || length > (int64_t)limit || esp_http_client_get_status_code(h) != 200) {
        return NULL;
    }
    // A zero declared length can mean a chunked response. Read through EOF even if
    // the parser has already received all data into its internal header buffer.
    size_t cap = length ? (size_t)length : limit;
    char *data = heap_caps_malloc(cap + 1, PSRAM);
    if (!data) return NULL;
    if (parser) parser->output->pcm = (uint8_t *)data;
    size_t used = 0;
    bool complete = false;
    while (time_left(h, deadline, INTERRUPT_POLL_MS)) {
        size_t left = cap + 1 - used;
        int wanted = left < IO_BYTES ? (int)left : IO_BYTES;
        int n = esp_http_client_read(h, data + used, wanted);
        if (n == -ESP_ERR_HTTP_EAGAIN) continue;
        if (n < 0 || n > wanted || esp_timer_get_time() >= deadline) break;
        if (n == 0) {
            if (!used || (length && used != cap) || !esp_http_client_is_complete_data_received(h)) break;
            data[used] = 0;
            complete = !parser || consume_lines(parser, data, used, true);
            break;
        }
        if (memchr(data + used, 0, (size_t)n)) break;
        used += (size_t)n;
        if (used > cap || (parser && !consume_lines(parser, data, used, false))) break;
    }
    if (parser) {
        // Prefix may already be playing. Wipe the remaining encoded data only.
        size_t pcm = parser->output->bytes;
        mbedtls_platform_zeroize(data + pcm, cap + 1 - pcm);
    } else if (!complete) {
        erase_free(data, cap + 1);
    }
    return complete ? data : NULL;
}

static char *post(int64_t until_us, operation_t op, const char *key, const char *body,
                  tts_parser_t *parser, bool *silence)
{
    if (!valid_key(key)) return NULL;
    // A slow model or a new TLS handshake can borrow time from other stages.
    const int64_t start = esp_timer_get_time();
    if (start >= until_us) return NULL;
    const int64_t limit_us = start + PHASE_LIMIT_MS * 1000;
    const int64_t deadline = until_us < limit_us ? until_us : limit_us;
    unsigned api_code = 0;
    esp_http_client_handle_t h = client_for(op, &api_code);
    if (!h) return NULL;
    char *data = NULL;
    if (configure(h, op, key) && time_left(h, deadline, CONNECT_MS) && send_body(h, body, deadline)) {
        int64_t len = fetch_headers(h, deadline);
        size_t limit = op == CHAT ? CHAT_LIMIT_BYTES : op == ASR ? ASR_LIMIT_BYTES : TTS_LIMIT_BYTES;
        if (op != ASR || api_code == API_OK) {
            data = receive_body(h, deadline, len, limit, parser);
        } else if (silence && api_code == API_SILENCE && len >= 0 &&
                   esp_http_client_get_status_code(h) == 200 && esp_timer_get_time() < deadline &&
                   (!turn_active || turn_active())) {
            *silence = true; // This status can have a zero-length body.
        }
    }
#ifdef ESP_PLATFORM
    static const char *const stage[] = {[ASR]="asr", [TTS]="tts", [CHAT]="chat"};
    ESP_LOGI("xiaote_voice", "%s http=%d api=%u received=%u ms=%lu", stage[op],
             esp_http_client_get_status_code(h), api_code, (unsigned)(data != NULL),
             (unsigned long)((esp_timer_get_time() - start) / 1000));
#endif
    // IDF owns a duplicate of the header value. Clear it before SDK cleanup.
    char *secret = NULL;
    const char *name = op == CHAT ? "Authorization" : "X-Api-Key";
    if (esp_http_client_get_header(h, name, &secret) == ESP_OK && secret) {
        mbedtls_platform_zeroize(secret, strlen(secret));
    }
    esp_http_client_cleanup(h);
    return data;
}

// Reject pathological nesting before entering cJSON's recursive parser on a task stack.
static bool shallow(const char *s)
{
    int depth = 0;
    bool quoted = false;
    for (; *s; ++s) {
        if (quoted && *s == '\\') {
            if (!s[1] || !strncmp(s + 1, "u0000", 5)) return false;
            ++s;
        } else if (*s == '"') {
            quoted = !quoted;
        } else if (!quoted && (*s == '{' || *s == '[')) {
            if (++depth > MAX_DEPTH) return false;
        } else if (!quoted && (*s == '}' || *s == ']')) {
            if (--depth < 0) return false;
        }
    }
    return !quoted && !depth;
}

static void clear_json(cJSON *node)
{
    for (; node; node = node->next) {
        if (node->valuestring) mbedtls_platform_zeroize(node->valuestring, strlen(node->valuestring));
        if (node->child) clear_json(node->child);
    }
}

char *volc_chat(int64_t until_us, const char *ark_key, const char *request_json)
{
    if (!request_json || !*request_json || strlen(request_json) > CHAT_LIMIT_BYTES) return NULL;
    char *data = post(until_us, CHAT, ark_key, request_json, NULL, NULL);
    if (data && !shallow(data)) {
        erase_free(data, strlen(data));
        return NULL;
    }
    return data;
}

static void put32(uint8_t *dst, uint32_t value)
{
    for (int i = 0; i < 4; i++) dst[i] = (uint8_t)(value >> (8 * i));
}

static char *asr_body(const int16_t *pcm, size_t count)
{
    static const char prefix[] = "{\"user\":{\"uid\":\"xiaote\"},\"audio\":{\"data\":\"";
    static const char suffix[] = "\"},\"request\":{\"model_name\":\"bigmodel\",\"enable_itn\":true}}";
    // 44 WAV header bytes plus one PCM byte align the first block to three
    // bytes. The remaining samples encode directly without a second WAV copy.
    uint8_t first[WAV_HEADER + 1] = "RIFF\0\0\0\0WAVEfmt \20\0\0\0\1\0\1\0";
    uint32_t bytes = (uint32_t)count * 2;
    put32(first + 4, bytes + 36);
    put32(first + 24, SAMPLE_RATE);
    put32(first + 28, SAMPLE_RATE * 2);
    first[32] = 2;
    first[34] = 16;
    memcpy(first + 36, "data", 4);
    put32(first + 40, bytes);
    first[WAV_HEADER] = ((const uint8_t *)pcm)[0];
    size_t size = sizeof(prefix) - 1 + 4 * ((WAV_HEADER + bytes + 2) / 3) + sizeof(suffix);
    char *body = heap_caps_malloc(size, PSRAM);
    if (!body) return NULL;
    memcpy(body, prefix, sizeof(prefix) - 1);
    unsigned char *dest = (unsigned char *)body + sizeof(prefix) - 1;
    size_t space = size - (sizeof(prefix) - 1), a = 0, b = 0;
    bool ok = !mbedtls_base64_encode(dest, space, &a, first, sizeof(first)) &&
              !mbedtls_base64_encode(dest + a, space - a, &b, (const uint8_t *)pcm + 1, bytes - 1);
    mbedtls_platform_zeroize(first, sizeof(first));
    if (!ok || a + b + sizeof(suffix) != space) {
        erase_free(body, size);
        return NULL;
    }
    memcpy(dest + a + b, suffix, sizeof(suffix));
    return body;
}

asr_result_t volc_asr_result(int64_t until_us, const char *speech_key, const int16_t *pcm,
                             size_t count, char *text, size_t capacity)
{
    if (!text || !capacity) return ASR_FAILED;
    text[0] = 0;
    if (!pcm || !count || count > ASR_LIMIT || !valid_key(speech_key)) return ASR_FAILED;
    char *body = asr_body(pcm, count);
    if (!body) return ASR_FAILED;
    bool silence = false;
    char *data = post(until_us, ASR, speech_key, body, NULL, &silence);
    erase_free(body, strlen(body));
    if (!data) return silence ? ASR_EMPTY : ASR_FAILED;
    cJSON *root = shallow(data) ? cJSON_ParseWithOpts(data, NULL, true) : NULL;
    cJSON *result = cJSON_GetObjectItemCaseSensitive(root, "result");
    cJSON *item = cJSON_GetObjectItemCaseSensitive(result, "text");
    asr_result_t status = cJSON_IsObject(result) && !result->child
                        ? ASR_EMPTY : asr_copy_text(cJSON_GetStringValue(item), text, capacity);
    clear_json(root);
    cJSON_Delete(root);
    erase_free(data, strlen(data));
    return status;
}

bool volc_asr(int64_t until_us, const char *speech_key, const int16_t *pcm,
              size_t count, char *text, size_t capacity)
{
    return volc_asr_result(until_us, speech_key, pcm, count, text, capacity) == ASR_TEXT;
}

static char *tts_body(const char *text)
{
    static const char prefix[] = "{\"req_params\":{\"text\":";
    static const char suffix[] = ",\"speaker\":\"zh_female_vv_uranus_bigtts\",\"model\":\"seed-tts-2.0-standard\","
        "\"audio_params\":{\"format\":\"pcm\",\"sample_rate\":16000,\"speech_rate\":-5}}}";
    cJSON *value = cJSON_CreateStringReference(text);
    if (!value) return NULL;
    char *quoted = cJSON_PrintUnformatted(value);
    cJSON_Delete(value);
    if (!quoted) return NULL;
    size_t n = strlen(quoted);
    char *body = heap_caps_malloc(sizeof(prefix) - 1 + n + sizeof(suffix), PSRAM);
    if (body) {
        memcpy(body, prefix, sizeof(prefix) - 1);
        memcpy(body + sizeof(prefix) - 1, quoted, n);
        memcpy(body + sizeof(prefix) - 1 + n, suffix, sizeof(suffix));
    }
    mbedtls_platform_zeroize(quoted, n);
    cJSON_free(quoted);
    return body;
}

static bool append_line(char *line, uint8_t *pcm, size_t *used, bool *done)
{
    cJSON *obj = shallow(line) ? cJSON_ParseWithOpts(line, NULL, true) : NULL;
    cJSON *code = cJSON_GetObjectItemCaseSensitive(obj, "code");
    cJSON *data = cJSON_GetObjectItemCaseSensitive(obj, "data");
    bool ok = cJSON_IsNumber(code);
    if (ok && code->valuedouble == API_OK) {
        *done = *used > 0 && !(*used & 1);
        ok = *done;
    } else if (ok && code->valuedouble == 0 && (!data || cJSON_IsNull(data) || cJSON_IsString(data))) {
        if (cJSON_IsString(data) && data->valuestring[0]) {
            const unsigned char *encoded = (const unsigned char *)data->valuestring;
            size_t n = strlen(data->valuestring), bytes = 0;
            size_t room = MAX_PCM - *used < n ? MAX_PCM - *used : n;
            ok = !(n % 4) && !strpbrk(data->valuestring, " \t\r\n") &&
                 !mbedtls_base64_decode(pcm + *used, room, &bytes, encoded, n);
            if (ok) *used += bytes;
        }
    } else {
        ok = false;
    }
    clear_json(obj);
    cJSON_Delete(obj);
    return ok;
}

bool volc_tts_stream(int64_t until_us, const char *speech_key, const char *text, volc_output_t *output)
{
    if (!output || output->pcm || output->bytes || !text || !*text ||
        strlen(text) > TTS_TEXT || !valid_key(speech_key)) return false;
    char *body = tts_body(text);
    if (!body) return false;
    tts_parser_t parser = {.output = output};
    bool complete = post(until_us, TTS, speech_key, body, &parser, NULL) != NULL;
    erase_free(body, strlen(body));
    return complete;
}

uint8_t *volc_tts(int64_t until_us, const char *speech_key, const char *text, size_t *pcm_bytes)
{
    if (!pcm_bytes) return NULL;
    *pcm_bytes = 0;
    volc_output_t output = {0};
    if (!volc_tts_stream(until_us, speech_key, text, &output)) {
        erase_free(output.pcm, output.bytes);
        return NULL;
    }
    *pcm_bytes = output.bytes;
    return output.pcm;
}
