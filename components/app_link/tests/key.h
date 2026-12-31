// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

typedef int esp_err_t;
typedef int nvs_handle_t;
#define ESP_OK 0
#define NVS_READWRITE 1
#define NVS_READONLY 0
#define ESP_ERR_NVS_NOT_FOUND 10
#define PSA_SUCCESS 0
#define PSA_ALG_SHA_256 2
#define ESP_LOGI(tag, fmt, ...) trace_pair(tag, fmt, __VA_ARGS__)
void trace_pair(const char *tag, const char *fmt, const char *digest);
int nvs_open(const char *ns, int mode, nvs_handle_t *h);
int nvs_get_blob(nvs_handle_t h, const char *key, void *dst, size_t *n);
int nvs_set_blob(nvs_handle_t h, const char *key, const void *data, size_t n);
int nvs_commit(nvs_handle_t h);
void nvs_close(nvs_handle_t h);
void esp_fill_random(void *data, size_t n);
int psa_crypto_init(void);
int psa_hash_compute(int alg, const uint8_t *data, size_t n, uint8_t *out, size_t size, size_t *used);
static inline void mbedtls_platform_zeroize(void *data, size_t n) { memset(data, 0, n); }
