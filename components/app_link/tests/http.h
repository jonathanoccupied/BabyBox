// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifndef MEDIA_ONLY_TEST
#define STUDIO_AGENT 1
#endif
#define STUDIO_HOST "192.0.2.1"
#define STUDIO_CERT "test certificate"
#define CONFIG_MBEDTLS_HAVE_TIME_DATE 1
#define CONFIG_ESP_HTTP_CLIENT_ENABLE_HTTPS 1
#define ESP_OK 0
#define ESP_ERR_HTTP_EAGAIN 0x7007
#define HTTP_TRANSPORT_OVER_SSL 3
#define HTTP_METHOD_GET 1
#define HTTP_METHOD_POST 2
#define ESP_LOGW(...) ((void)0)

typedef int esp_err_t;
#define HTTP_EVENT_ON_HEADER 2
typedef struct { int event_id; const char *header_key,*header_value; } esp_http_client_event_t;
typedef struct {
    esp_err_t (*event_handler)(esp_http_client_event_t *);
    const char *host, *path, *cert_pem, *common_name;
    int port, method, transport_type, timeout_ms, buffer_size, buffer_size_tx;
    int max_authorization_retries;
    bool disable_auto_redirect, skip_cert_common_name_check;
} esp_http_client_config_t;
typedef struct fake_client *esp_http_client_handle_t;
int64_t esp_timer_get_time(void);
esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t *cfg);
int esp_http_client_set_header(esp_http_client_handle_t h, const char *name, const char *value);
int esp_http_client_set_timeout_ms(esp_http_client_handle_t h, int ms);
int esp_http_client_open(esp_http_client_handle_t h, int len);
int esp_http_client_write(esp_http_client_handle_t h, const char *data, int len);
int64_t esp_http_client_fetch_headers(esp_http_client_handle_t h);
int esp_http_client_get_status_code(esp_http_client_handle_t h);
int esp_http_client_read(esp_http_client_handle_t h, char *dst, int len);
bool esp_http_client_is_complete_data_received(esp_http_client_handle_t h);
int esp_http_client_cleanup(esp_http_client_handle_t h);
