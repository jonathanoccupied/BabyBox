// SPDX-License-Identifier: Apache-2.0
#include <stdint.h>
#include <string.h>
#include "link_internal.h"
#include "esp_log.h"
#include "esp_random.h"
#include "mbedtls/platform_util.h"
#include "nvs.h"
#include "psa/crypto.h"

#define KEY_NS "xiaote"
#define KEY_NAME "studio_key"
enum { KEY_BYTES = 32, HEX_SIZE = 2 * KEY_BYTES + 1 };

// Published once by the Wi-Fi task before connection. Read-only thereafter.
static char key_hex[HEX_SIZE];

static void hex_encode(char *dst, const uint8_t *src)
{
    static const char alphabet[] = "0123456789abcdef";
    for (unsigned i = 0; i < KEY_BYTES; i++) {
        *dst++ = alphabet[src[i] >> 4];
        *dst++ = alphabet[src[i] & 15];
    }
    *dst = 0;
}

static bool verify_saved(const uint8_t *key)
{
    nvs_handle_t h;
    if (nvs_open(KEY_NS, NVS_READONLY, &h) != ESP_OK) return false;
    uint8_t saved[KEY_BYTES];
    size_t size = sizeof(saved);
    bool ok = nvs_get_blob(h, KEY_NAME, saved, &size) == ESP_OK &&
              size == sizeof(saved) && !memcmp(key, saved, size);
    nvs_close(h);
    mbedtls_platform_zeroize(saved, sizeof(saved));
    return ok;
}

static bool load_or_create(uint8_t *key,bool allow_create)
{
    nvs_handle_t h;
    if (nvs_open(KEY_NS, allow_create ? NVS_READWRITE : NVS_READONLY, &h) != ESP_OK) return false;
    size_t size = KEY_BYTES;
    esp_err_t err = nvs_get_blob(h, KEY_NAME, key, &size);
    if (!allow_create || err != ESP_ERR_NVS_NOT_FOUND) {
        nvs_close(h);
        return err == ESP_OK && size == KEY_BYTES;
    }
    // Called after esp_wifi_start(), when RF entropy is available.
    esp_fill_random(key, KEY_BYTES);
    bool committed = nvs_set_blob(h, KEY_NAME, key, KEY_BYTES) == ESP_OK &&
                     nvs_commit(h) == ESP_OK;
    nvs_close(h);
    return committed && verify_saved(key);
}

bool link_prepare_key(bool allow_create)
{
    uint8_t key[KEY_BYTES], digest[KEY_BYTES];
    size_t used = 0;
    bool ok = load_or_create(key,allow_create) && psa_crypto_init() == PSA_SUCCESS &&
              psa_hash_compute(PSA_ALG_SHA_256, key, sizeof(key), digest, sizeof(digest),
                               &used) == PSA_SUCCESS && used == sizeof(digest);
    if (ok) {
        char fingerprint[HEX_SIZE];
        hex_encode(fingerprint, digest);
        hex_encode(key_hex, key);
        ESP_LOGI("xiaote_link", "pair_sha256=%s", fingerprint);
    }
    mbedtls_platform_zeroize(key, sizeof(key));
    mbedtls_platform_zeroize(digest, sizeof(digest));
    return ok;
}

const char *link_key_hex(void) { return key_hex; }
