#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d "$PWD/tests/build-test.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
json=../../managed_components/espressif__cjson/cJSON
cc -std=c11 -Wall -Wextra -Werror -Wno-deprecated-declarations -O1 -g -I. -I"$json" -fsanitize=address,undefined \
 -fprofile-instr-generate -fcoverage-mapping tests/test_chat.c talk.c "$json/cJSON.c" -o "$tmp/chat"
LLVM_PROFILE_FILE="$tmp/run.profraw" "$tmp/chat"
xcrun llvm-profdata merge -sparse "$tmp"/*.profraw -o "$tmp/prof"
xcrun llvm-cov report "$tmp/chat" -instr-profile="$tmp/prof" talk.c
