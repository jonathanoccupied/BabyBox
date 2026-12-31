#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d "$PWD/tests/build-recordings.XXXXXX")
trap 'rm -rf "$out"' EXIT
mkdir -p "$out/psa" "$out/mbedtls"
for file in psa/crypto mbedtls/platform_util esp_heap_caps esp_log esp_err; do
  printf '#include "key.h"\n' > "$out/$file.h"
done
cc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fprofile-instr-generate -fcoverage-mapping \
    -I. -Iinclude -I../app_media/include -Itests -I"$out" tests/test_recordings.c -o "$out/test"
(cd "$out" && LLVM_PROFILE_FILE=coverage.profraw ./test)
xcrun llvm-profdata merge -sparse "$out/coverage.profraw" -o "$out/profile"
xcrun llvm-cov report "$out/test" -instr-profile="$out/profile" recording_sync.c
