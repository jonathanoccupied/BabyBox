#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d "$PWD/tests/build-test.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
json=../../managed_components/espressif__cjson/cJSON
mkdir "$tmp/mbedtls" "$tmp/freertos"
echo 'void vTaskDelay(unsigned);' > "$tmp/freertos/task.h"
echo '#include <stdint.h>' > "$tmp/freertos/FreeRTOS.h"
for hdr in esp_random mbedtls/platform_util; do echo '#include "key.h"' > "$tmp/$hdr.h"; done
echo '#include <stdint.h>
int64_t esp_timer_get_time(void);' > "$tmp/esp_timer.h"
echo 'unsigned app_media_volume(void);
int app_media_message_count(void);' > "$tmp/app_media.h"
cc -std=c11 -Wall -Wextra -Werror -Wno-deprecated-declarations -O1 -g -I. -Iinclude -Itests -I"$tmp" -I"$json" \
 -fsanitize=address,undefined -fprofile-instr-generate -fcoverage-mapping \
 tests/test_agent_client.c agent_client.c talk.c "$json/cJSON.c" -o "$tmp/test"
LLVM_PROFILE_FILE="$tmp/run.profraw" "$tmp/test"
xcrun llvm-profdata merge -sparse "$tmp"/*.profraw -o "$tmp/prof"
xcrun llvm-cov report "$tmp/test" -instr-profile="$tmp/prof" agent_client.c
