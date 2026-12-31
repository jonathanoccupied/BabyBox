// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CONFIG_MBEDTLS_HAVE_TIME_DATE 1
#define CONFIG_ESP_HTTP_CLIENT_ENABLE_HTTPS 1
#define CONFIG_MBEDTLS_CERTIFICATE_BUNDLE 1
#define CONFIG_MBEDTLS_BASE64_C 1
#define CONFIG_LOG_MAXIMUM_LEVEL 3
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
#define HTTP_METHOD_POST 2
#define HTTP_TRANSPORT_OVER_SSL 1
#define HTTP_EVENT_ON_HEADER 2
#define ESP_OK 0
#define ESP_ERR_HTTP_EAGAIN 0x7007

typedef int esp_err_t;
typedef struct client *esp_http_client_handle_t;
typedef struct {
    int event_id;
    void *user_data;
    char *header_key, *header_value;
} esp_http_client_event_t;

typedef struct {
    const char *url;
    int method, timeout_ms, buffer_size, buffer_size_tx, max_authorization_retries;
    int transport_type;
    bool disable_auto_redirect, skip_cert_common_name_check;
    int (*crt_bundle_attach)(void *);
    int (*event_handler)(esp_http_client_event_t *);
    void *user_data;
} esp_http_client_config_t;

void *heap_caps_malloc(size_t bytes, uint32_t caps);
void esp_fill_random(void *buf, size_t len);
int64_t esp_timer_get_time(void);
int esp_crt_bundle_attach(void *conf);
int mbedtls_base64_encode(unsigned char *, size_t, size_t *, const unsigned char *, size_t);
int mbedtls_base64_decode(unsigned char *, size_t, size_t *, const unsigned char *, size_t);
void mbedtls_platform_zeroize(void *buf, size_t len);
esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t *);
int esp_http_client_set_header(esp_http_client_handle_t, const char *, const char *);
int esp_http_client_get_header(esp_http_client_handle_t, const char *, char **);
int esp_http_client_set_timeout_ms(esp_http_client_handle_t, int);
int esp_http_client_open(esp_http_client_handle_t, int);
int esp_http_client_write(esp_http_client_handle_t, const char *, int);
int64_t esp_http_client_fetch_headers(esp_http_client_handle_t);
int esp_http_client_get_status_code(esp_http_client_handle_t);
int esp_http_client_read(esp_http_client_handle_t, char *, int);
bool esp_http_client_is_complete_data_received(esp_http_client_handle_t);
int esp_http_client_cleanup(esp_http_client_handle_t);
