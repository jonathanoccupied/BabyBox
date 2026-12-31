# BabyBox · Network settings

[Application guide](../../README.md) · [Studio connection](../app_link/README.md) · [Voice input](../app_speech/README.md)

`app_config`

Reads application configuration through the public `mosaico_shared_get()` API.
Vibe Mode provisions the board. Applications consume values saved in the
`sysmeta` NVS partition, `shared` namespace. This component depends on the public
Vibe Mode application adapter, ESP-IDF error types and Mbed TLS zeroization. It does not import
private Vibe Mode code, initialize Wi-Fi, write NVS, cache or log values.

`app_config_load_wifi()` reads `wifi_ssid` and `wifi_password` into a caller-owned
`app_config_wifi_t`. No initialization or teardown is required. Call from task
context with exclusive access to the output. Concurrent calls with separate
outputs share no component state. Reads are synchronous and use the NVS API's
timing. There is no retry loop or application deadline. The pair uses two reads,
so callers must serialize any application-side shared-configuration writer.
Vibe Mode provisions the values while its firmware is running. The application
reads them after switching firmware.

On success, SSID is 1..32 bytes. Password is either an empty string for an open
network, 8..63 printable ASCII bytes, or a 64-digit hexadecimal PSK. Buffers include
the trailing NUL. Both keys must exist. A missing password is a configuration error.
The loader does not truncate strings. It returns `ESP_ERR_NVS_NOT_FOUND` for a
missing namespace/key, `ESP_ERR_NVS_INVALID_LENGTH` for an oversized value,
`ESP_ERR_INVALID_ARG` for invalid credentials or NULL output, and propagates
other storage errors. Every failure clears a non-NULL output in full.
Successful reads describe saved configuration, not current network connectivity.

The [Studio connection](../app_link/README.md) loads this configuration once during
startup. It copies the credential fields to the station configuration, uses
`WIFI_STORAGE_RAM` and clears its temporary configuration with
`mbedtls_platform_zeroize()`. Missing or invalid credentials leave BabyBox
available offline. Keep provider credentials on Studio. A standard build without
`build-local/studio.h` or legacy `setup.h` does not require any cloud credentials.

## Read a non-sensitive shared label

To display an optional label, add a custom `device_label` in Vibe Mode under
Settings > Shared information. The consuming component reads it using the public API.

```c
#include "mbedtls/platform_util.h"
#include "mosaico_shared.h"

static esp_err_t use_shared_device_label(void)
{
    char device_label[257] = {0};
    esp_err_t err = mosaico_shared_get("device_label", device_label, sizeof(device_label));
    if (err == ESP_OK) {
        /* Validate the label before display. Do not log shared values.
         * Finish any asynchronous use or transfer ownership before clearing. */
    }
    mbedtls_platform_zeroize(device_label, sizeof(device_label));
    return err; /* Caller handles missing/invalid configuration without erasing NVS. */
}
```

Declare `esp_mosaico_app_recovery` and `mbedtls` as private CMake dependencies for
that example. Shared keys contain 1..15 lowercase ASCII letters, digits or
underscores. General values contain up to 256 UTF-8 bytes plus NUL. Custom keys
have application-defined meaning. Validate their contents and coordinate names
because shared information is common to all Ideas. Factory reset clears it.
Keep application-owned runtime state separate. Never hardcode real credentials,
log their values, erase `sysmeta` on an initialization error, or silently fall
back to a different credential store.

The PC backend builds only the portable UI controller and its host adapter.
It does not read device NVS. Future host integrations should inject explicit test
configuration at their platform boundary.
