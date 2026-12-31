// SPDX-License-Identifier: Apache-2.0
#include <assert.h>
#include "link_internal.h"
#include "key.h"

static enum { GOOD, NO_NVS, READ_ERR, SHORT, WRITE_ERR, COMMIT_ERR, CORRUPT, BAD_HASH } mode;
static bool exists;
static int writes, opens, traces;
static uint8_t store[32];
void trace_pair(const char *tag, const char *fmt, const char *digest)
{
    assert(!strcmp(tag, "xiaote_link") && !strcmp(fmt, "pair_sha256=%s"));
    assert(strlen(digest) == 64 && strspn(digest, "f") == 64);
    traces++;
}
int nvs_open(const char *ns, int access, nvs_handle_t *h)
{
    assert(!strcmp(ns, "xiaote") && !opens);
    if (mode == NO_NVS) return -1;
    *h = access;
    opens++;
    return ESP_OK;
}
int nvs_get_blob(nvs_handle_t h, const char *key, void *dst, size_t *n)
{
    assert(opens == 1 && !strcmp(key, "studio_key") && *n == 32);
    if (mode == READ_ERR) return -1;
    if (mode == SHORT) { *n = 5; return ESP_OK; }
    if (!exists) return ESP_ERR_NVS_NOT_FOUND;
    memcpy(dst, store, *n);
    if (h == NVS_READONLY && mode == CORRUPT) ((uint8_t *)dst)[0]++;
    return ESP_OK;
}
int nvs_set_blob(nvs_handle_t h, const char *key, const void *data, size_t n)
{
    assert(h == NVS_READWRITE && !exists && !strcmp(key, "studio_key") && n == 32);
    if (mode == WRITE_ERR) return -1;
    memcpy(store, data, n);
    writes++;
    return ESP_OK;
}
int nvs_commit(nvs_handle_t h)
{
    assert(h == NVS_READWRITE);
    if (mode == COMMIT_ERR) return -1;
    exists = true;
    return ESP_OK;
}
void nvs_close(nvs_handle_t h) { (void)h; assert(opens == 1); opens--; }
void esp_fill_random(void *data, size_t n) { assert(n == 32); memset(data, 0x0a, n); }
int psa_crypto_init(void) { return PSA_SUCCESS; }
int psa_hash_compute(int alg, const uint8_t *data, size_t n, uint8_t *out, size_t size, size_t *used)
{
    assert(alg == PSA_ALG_SHA_256 && n == 32 && !memcmp(data, store, n) && size == 32);
    memset(out, 0xff, 32);
    *used = 32;
    return mode == BAD_HASH ? -1 : PSA_SUCCESS;
}
int main(void)
{
    for (mode = NO_NVS; mode <= BAD_HASH; mode++) {
        exists = false;
        assert(!link_prepare_key(true) && !opens && !traces);
    }
    mode = GOOD;
    exists = false;
    writes = 0;
    assert(!link_prepare_key(false) && !opens && !writes && !exists);
    assert(link_prepare_key(true) && !opens && traces == 1 && writes == 1);
    const char *hex = link_key_hex();
    assert(strlen(hex) == 64);
    for (int i = 0; i < 32; i++) assert(!strncmp(hex + 2*i, "0a", 2));
    assert(link_prepare_key(false) && !opens && traces == 2 && writes == 1);
    return 0;
}
