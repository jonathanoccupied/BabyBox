#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d "$PWD/tests/build-thumbs.XXXXXX")
trap 'rm -rf "$out"' EXIT
mkdir -p "$out/freertos"
for name in esp_log esp_heap_caps esp_timer freertos/FreeRTOS freertos/task freertos/semphr freertos/idf_additions; do
    printf '#include "test_sync.h"\n' > "$out/$name.h"
done
printf 'int64_t esp_timer_get_time(void);\n' >> "$out/esp_timer.h"
printf 'typedef int esp_err_t;\n' > "$out/esp_err.h"
json=../../managed_components/espressif__cjson/cJSON
cc -I"$json" -Wno-deprecated-declarations -std=c11 -Wall -Wextra -Werror -g -Iinclude -I. -Itests -I"$out" -I../app_media/include \
    -pthread -fsanitize=address,undefined -fprofile-instr-generate -fcoverage-mapping \
    tests/test_audio_cards.c "$json/cJSON.c" -o "$out/test"
LLVM_PROFILE_FILE="$out/thumb.profraw" "$out/test"
xcrun llvm-profdata merge -sparse "$out/thumb.profraw" -o "$out/profile"
xcrun llvm-cov report "$out/test" -instr-profile="$out/profile" audio_cards.c voice_cache.c
