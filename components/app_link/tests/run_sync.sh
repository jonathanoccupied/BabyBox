#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d "$PWD/tests/build-sync.XXXXXX")
trap 'rm -rf "$out"' EXIT
mkdir -p "$out/freertos"
for name in esp_log esp_heap_caps freertos/FreeRTOS freertos/task freertos/semphr freertos/idf_additions; do
    printf '#include "test_sync.h"\n' > "$out/$name.h"
done
json=../../managed_components/espressif__cjson/cJSON
cc -std=c11 -Wno-deprecated-declarations -fsanitize=address,undefined -g -c "$json/cJSON.c" -o "$out/cJSON.o"
cc -std=c11 -Wall -Wextra -Werror -g -Iinclude -I. -Itests -I"$out" -I"$json" \
    -pthread -fsanitize=address,undefined -fprofile-instr-generate -fcoverage-mapping \
    tests/test_sync.c media_sync.c sync_guard.c media_catalog.c media_persist.c "$out/cJSON.o" -o "$out/test"
SHUTDOWN=1 LLVM_PROFILE_FILE="$out/shutdown.profraw" "$out/test"
DEMAND=1 LLVM_PROFILE_FILE="$out/demand.profraw" "$out/test"
for mode in online withdrawn lost invalid interrupted playing failed fallback; do
    EARLY_BOOT="$mode" LLVM_PROFILE_FILE="$out/$mode.profraw" "$out/test"
done
RETRY_WARM=1 LLVM_PROFILE_FILE="$out/retry.profraw" "$out/test"
HOT_CACHE=1 LLVM_PROFILE_FILE="$out/hot.profraw" "$out/test"
COLD_START=1 LLVM_PROFILE_FILE="$out/cold.profraw" "$out/test"
LLVM_PROFILE_FILE="$out/sync.profraw" python3 -B tests/test_sync_train.py "$out/test" "$out"
xcrun llvm-profdata merge -sparse "$out"/*.profraw -o "$out/profile"
xcrun llvm-cov report "$out/test" -instr-profile="$out/profile" media_sync.c sync_guard.c media_catalog.c media_persist.c
