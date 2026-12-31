#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d "$PWD/tests/build-volc.XXXXXX")
trap 'rm -rf "$out"' EXIT
mkdir -p "$out/mbedtls"
for name in esp_http_client esp_timer esp_log esp_crt_bundle esp_heap_caps esp_random sdkconfig \
            mbedtls/base64 mbedtls/platform_util; do
    printf '#include "test_volc_sdk.h"\n' > "$out/$name.h"
done
json=../../managed_components/espressif__cjson/cJSON
cc -std=c11 -g -Wno-deprecated-declarations -fsanitize=address,undefined -c "$json/cJSON.c" -o "$out/json.o"
cc -std=c11 -Wall -Wextra -Werror -g -I. -Itests -I"$out" -I"$json" \
    -fsanitize=address,undefined -fprofile-instr-generate -fcoverage-mapping \
    tests/test_volc.c volc_voice.c "$out/json.o" -lresolv -o "$out/volc"
LLVM_PROFILE_FILE="$out/volc.profraw" "$out/volc"
xcrun llvm-profdata merge -sparse "$out/volc.profraw" -o "$out/profile"
xcrun llvm-cov report "$out/volc" -instr-profile="$out/profile" volc_voice.c
