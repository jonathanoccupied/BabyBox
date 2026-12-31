#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
sr=${1:-../../managed_components/espressif__esp-sr}
mkdir "$tmp/bsp" "$tmp/freertos"
for name in esp_err esp_log esp_codec_dev esp_partition esp_heap_caps freertos/FreeRTOS freertos/task bsp/esp_mosaico; do
    echo '#include "test_hal.h"' > "$tmp/$name.h"
done
cc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -isystem "$sr/include/esp32s31" -isystem "$sr/src/include" \
    -I"$tmp" -Itests -Iinclude -fprofile-instr-generate -fcoverage-mapping tests/test_speech.c -o "$tmp/test_speech"
LLVM_PROFILE_FILE="$tmp/out.profraw" "$tmp/test_speech" "$sr/model/multinet_model/mn7_cn/vocab" "${2:-../../build/srmodels/srmodels.bin}"
xcrun llvm-profdata merge -sparse "$tmp/out.profraw" -o "$tmp/out.profdata"
xcrun llvm-cov report "$tmp/test_speech" -instr-profile="$tmp/out.profdata" -ignore-filename-regex='tests/'
