#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d "$PWD/tests/build-panel.XXXXXX")
trap 'rm -rf "$out"' EXIT
mkdir -p "$out/bsp"
for name in esp_lcd_io_spi sdkconfig bsp/esp_mosaico; do
    printf '#include "test_panel_sdk.h"\n' > "$out/$name.h"
done
for profile in normal direct no_spiram; do
    case "$profile" in
        normal) set -- ;;
        direct) set -- -DAPP_DISPLAY_PSRAM_DMA_DIRECT=1 -DCONFIG_SPIRAM=1 ;;
        no_spiram) set -- -DAPP_DISPLAY_PSRAM_DMA_DIRECT=1 ;;
    esac
    cc -std=c11 -Wall -Wextra -Werror -g -Itests -I"$out" "$@" \
        -fsanitize=address,undefined -fprofile-instr-generate -fcoverage-mapping \
        tests/test_panel.c panel_spi.c -o "$out/$profile"
    LLVM_PROFILE_FILE="$out/$profile.profraw" "$out/$profile"
done
xcrun llvm-profdata merge -sparse "$out"/*.profraw -o "$out/profile"
xcrun llvm-cov report "$out/normal" -instr-profile="$out/profile" panel_spi.c
for name in esp_gsp_esp_lcd esp_err sdkconfig esp_check esp_log bsp/esp_mosaico; do
    printf '#include "test_display_sdk.h"\n' > "$out/$name.h"
done
cc -std=c11 -Wall -Wextra -Werror -g -Itests -Iinclude -I"$out" \
   -fsanitize=address,undefined -fprofile-instr-generate -fcoverage-mapping \
   tests/test_display.c app_display.c -o "$out/display"
LLVM_PROFILE_FILE="$out/display.profraw" "$out/display"
xcrun llvm-profdata merge -sparse "$out/display.profraw" -o "$out/display-profile"
xcrun llvm-cov report "$out/display" -instr-profile="$out/display-profile" app_display.c
