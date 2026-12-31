#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=build-tests/expedition
mkdir -p "$out"
d=components/app_hello
for w in ${*:-ball water force light engineer}; do
    cc -std=c11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined \
        -fprofile-instr-generate -fcoverage-mapping -I"$d" -I"$d/lab" \
        "tests/test_${w}_world.c" "$d/lab/${w}_world.c" "$d"/lab/art.c "$d"/reading/ink.c -lm -o "$out/$w"
    LLVM_PROFILE_FILE="$out/$w.profraw" "$out/$w"
    xcrun llvm-profdata merge -sparse "$out/$w.profraw" -o "$out/$w.profdata"
    xcrun llvm-cov report "$out/$w" -instr-profile="$out/$w.profdata" "$d/lab/${w}_world.c"
done
