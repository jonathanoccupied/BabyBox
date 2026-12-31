#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=build-tests/lab-audio
mkdir -p "$out"
d=components/app_hello
cc -std=c11 -g -O0 -Wall -Wextra -Werror -fsanitize=address,undefined \
   -fprofile-instr-generate -fcoverage-mapping -I"$d" tests/test_lab_audio.c \
   "$d/lab/audio.c" "$d/reading/deck.c" -lz -o "$out/test"
LLVM_PROFILE_FILE="$out/lab.profraw" "$out/test" "$@"
xcrun llvm-profdata merge -sparse "$out/lab.profraw" -o "$out/lab.profdata"
xcrun llvm-cov report "$out/test" -instr-profile="$out/lab.profdata" "$d/lab/audio.c"
