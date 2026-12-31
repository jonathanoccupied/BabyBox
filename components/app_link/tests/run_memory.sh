#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
# Only the NVS declarations in the existing host HAL are used.
printf '#include "key.h"\n' > "$out/nvs.h"
cc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
    -fprofile-instr-generate -fcoverage-mapping -I. -Itests -I"$out" \
    tests/test_memory.c toy_memory.c -o "$out/test_memory"
LLVM_PROFILE_FILE="$out/create.profraw" "$out/test_memory" create "$out/nvs"
LLVM_PROFILE_FILE="$out/check.profraw" "$out/test_memory" check "$out/nvs"
xcrun llvm-profdata merge -sparse "$out"/*.profraw -o "$out/profile"
xcrun llvm-cov report "$out/test_memory" -instr-profile="$out/profile" toy_memory.c
