#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d "$PWD/tests/build-store.XXXXXX")
trap 'rm -rf "$out"' EXIT
mkdir -p "$out/freertos" "$out/nand"
for name in esp_heap_caps freertos/FreeRTOS freertos/semphr; do
    printf '#include "test_store_sdk.h"\n' > "$out/$name.h"
done
printf '#include <stdbool.h>\n#include <stddef.h>\nbool nand_mount_existing(size_t *, size_t *);\n' > "$out/nand_mount.h"
cc -std=c11 -Wall -Wextra -Werror -g -I"$out" -I. -Itests -pthread \
    -DMEDIA_STORE_ROOT='"nand/xiaote"' -fsanitize=address,undefined \
    -fprofile-instr-generate -fcoverage-mapping tests/test_store.c media_store.c -o "$out/test"
cd "$out"
LLVM_PROFILE_FILE="$out/store.profraw" ./test
LLVM_PROFILE_FILE="$out/restart.profraw" ./test restart
xcrun llvm-profdata merge -sparse store.profraw restart.profraw -o profile
xcrun llvm-cov report ./test -instr-profile=profile ../../media_store.c
