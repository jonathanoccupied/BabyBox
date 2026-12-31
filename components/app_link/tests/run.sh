#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d "$PWD/tests/build-test.XXXXXX")
trap 'rm -rf "$out"' EXIT

build() {
    suite=$1
    shift
    cc -DXT_STUDIO -std=c11 -Wall -Wextra -Werror -g -Iinclude -I. -Itests -I"$out" \
        -fsanitize=address,undefined -fprofile-instr-generate -fcoverage-mapping \
        "tests/test_$suite.c" "$@" -o "$out/$suite"
    if [ "$suite" = wifi ]; then
        for step in $(seq 0 20); do
            LLVM_PROFILE_FILE="$out/$suite-$step.profraw" "$out/$suite" "$step"
        done
    else
        LLVM_PROFILE_FILE="$out/$suite.profraw" "$out/$suite"
    fi
    echo "$suite passed"
}

build offline offline.c
build protocol link_protocol.c
for name in esp_http_client esp_timer esp_log sdkconfig studio; do
    printf '#include "http.h"\n' > "$out/$name.h"
done
build http -DMEDIA_ONLY_TEST link_http.c link_protocol.c
build http link_http.c link_protocol.c
mkdir -p "$out/psa" "$out/mbedtls"
for name in nvs esp_random esp_log psa/crypto mbedtls/platform_util; do
    printf '#include "key.h"\n' > "$out/$name.h"
done
build key link_key.c
mkdir -p "$out/freertos"
for name in esp_event esp_heap_caps esp_log esp_netif esp_netif_sntp esp_timer esp_wifi \
            esp_wifi_default app_config freertos/FreeRTOS freertos/task; do
    printf '#include "wifi.h"\n' > "$out/$name.h"
done
build wifi link_wifi.c

xcrun llvm-profdata merge -sparse "$out"/*.profraw -o "$out/profile"
xcrun llvm-cov report "$out/wifi" -object "$out/key" -object "$out/http" -object "$out/offline" \
    -instr-profile="$out/profile" link_wifi.c link_key.c link_http.c link_protocol.c offline.c
