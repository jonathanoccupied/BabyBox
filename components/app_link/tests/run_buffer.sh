#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d "$PWD/tests/build-buffer.XXXXXX")
trap 'rm -rf "$out"' EXIT
mkdir -p "$out/freertos"
for name in esp_log esp_timer esp_heap_caps freertos/FreeRTOS freertos/task freertos/semphr freertos/idf_additions; do
    printf '#include "test_buffer_sdk.h"\n' > "$out/$name.h"
done
cc -std=c11 -Wall -Wextra -Werror -g -I. -Itests -I"$out" -pthread \
    -fsanitize=address,undefined -fprofile-instr-generate -fcoverage-mapping \
    tests/test_buffer.c stream_buffer.c -o "$out/test"
LLVM_PROFILE_FILE="$out/buffer.profraw" "$out/test"
xcrun llvm-profdata merge -sparse "$out/buffer.profraw" -o "$out/profile"
xcrun llvm-cov report "$out/test" -instr-profile="$out/profile" stream_buffer.c
