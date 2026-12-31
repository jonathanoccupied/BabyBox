#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
d=components/app_hello
out=build-tests/board-settings
mkdir -p "$out/bsp" "$out/freertos"
for name in bsp/esp_mosaico esp_log esp_random iris_ota_support nvs esp_iris freertos/FreeRTOS freertos/task; do
    printf '#pragma once\n' > "$out/$name.h"
done
cc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined \
    -fprofile-instr-generate -fcoverage-mapping -I"$out" -Itests/ui_stub -I"$d" \
    tests/test_board_settings.c -o "$out/adapter"
LLVM_PROFILE_FILE="$out/board.profraw" "$out/adapter"
xcrun llvm-profdata merge -sparse "$out/board.profraw" -o "$out/board.profdata"
xcrun llvm-cov report "$out/adapter" -instr-profile="$out/board.profdata" \
    "$d/board_settings.c" "$d/motion.h"
