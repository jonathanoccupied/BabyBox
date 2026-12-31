#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d "$PWD/tests/build-test.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
json=../../managed_components/espressif__cjson/cJSON
mkdir "$tmp/freertos" "$tmp/mbedtls"
for name in esp_timer esp_heap_caps esp_log freertos/FreeRTOS freertos/task freertos/idf_additions mbedtls/platform_util; do
    printf '#include "captions_sdk.h"\n' > "$tmp/$name.h"
done
cc -std=c11 -Wall -Wextra -Werror -Wno-deprecated-declarations -O1 -g -pthread -I. -Iinclude -Itests -I"$tmp" -I"$json" \
 -fsanitize=address,undefined -fprofile-instr-generate -fcoverage-mapping \
 tests/test_captions.c captions.c "$json/cJSON.c" -o "$tmp/test"
LLVM_PROFILE_FILE="$tmp/run.profraw" "$tmp/test"
xcrun llvm-profdata merge -sparse "$tmp"/*.profraw -o "$tmp/prof"
xcrun llvm-cov report "$tmp/test" -instr-profile="$tmp/prof" captions.c
