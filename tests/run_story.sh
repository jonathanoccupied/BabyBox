#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
d=components/app_hello
out=build-tests/story
mkdir -p "$out/freertos"
for name in app_media freertos/FreeRTOS; do
    printf '#pragma once\n' > "$out/$name.h"
done

check_story_unit() {
    name=$1
    src=$2
    shift 2
    cc -std=c11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined \
        -fprofile-instr-generate -fcoverage-mapping -I"$out" -I"$d" \
        "tests/test_$name.c" "$@" -o "$out/$name"
    LLVM_PROFILE_FILE="$out/$name.profraw" "$out/$name"
    xcrun llvm-profdata merge -sparse "$out/$name.profraw" -o "$out/$name.profdata"
    xcrun llvm-cov report "$out/$name" -instr-profile="$out/$name.profdata" "$d/$src"
}
check_story_unit story lab/story.c "$d/lab/story.c"
check_story_unit story_art lab/story_art.c "$d/lab/story_art.c" "$d/reading/ink.c"
check_story_unit narration reading_audio.c
