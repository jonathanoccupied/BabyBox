#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d "$PWD/tests/build-test.XXXXXXXX")
trap 'rm -rf "$out"' EXIT
mkdir "$out/driver" "$out/freertos" "$out/bsp"
for name in esp_err esp_codec_dev esp_heap_caps esp_log esp_timer esp_partition driver/jpeg_decode \
    bsp/esp_mosaico freertos/FreeRTOS freertos/task freertos/queue freertos/semphr; do
    printf '#include "hal.h"\n' > "$out/$name.h"
done
build_test() {
    cc -std=c11 -Wall -Wextra -Werror -O1 -g -I. -Iinclude -Itests -I"$out" \
        -fsanitize=address,undefined -fprofile-instr-generate -fcoverage-mapping "$@" \
        -DMESSAGE_ARCHIVE_ROOT='"recordings"' media_core.c message_store.c message_archive.c
}
build_test tests/test_media.c -o "$out/test"
build_test tests/test_archive.c -o "$out/archive"
build_test tests/test_worker.c app_media.c media_video.c message_cards.c -o "$out/worker"
(cd "$out" && LLVM_PROFILE_FILE="$out/archive.profraw" ./archive)
LLVM_PROFILE_FILE="$out/run.profraw" "$out/test"
LLVM_PROFILE_FILE="$out/worker.profraw" "$out/worker"
LLVM_PROFILE_FILE="$out/plain.profraw" "$out/worker" without-observer
mkdir "$out/device"
(cd "$out/device" && LLVM_PROFILE_FILE="$out/append.profraw" ../worker journal first)
(cd "$out/device" && LLVM_PROFILE_FILE="$out/reboot.profraw" ../worker journal reboot)
(cd "$out/device" && LLVM_PROFILE_FILE="$out/early.profraw" ../worker journal early)
(cd "$out/device" && LLVM_PROFILE_FILE="$out/damaged.profraw" ../worker journal damaged)
xcrun llvm-profdata merge -sparse "$out"/*.profraw -o "$out/coverage"
xcrun llvm-cov report "$out/worker" -instr-profile="$out/coverage" \
    media_core.c message_store.c message_archive.c app_media.c media_video.c message_cards.c media_stream.h video_timing.h include/app_media_frames.h
