#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d "$PWD/tests/build-bear.XXXXXX")
trap 'rm -rf "$out"' EXIT
mkdir "$out/frames" "$out/freertos"
for name in esp_heap_caps freertos/FreeRTOS freertos/task freertos/semphr freertos/idf_additions; do
    printf '#include "test_bear_sdk.h"\n' > "$out/$name.h"
done
ffmpeg -loglevel error -f lavfi -i 'color=red:s=480x480,drawbox=x=0:y=240:w=480:h=240:color=blue:t=fill' \
    -frames:v 1 -pix_fmt yuvj420p -q:v 2 -update 1 "$out/frames/00.jpg"
ffmpeg -loglevel error -f lavfi -i 'color=red:s=320x240' -frames:v 1 -update 1 "$out/frames/01.jpg"
printf 'not an image' > "$out/frames/02.jpg"
build_test() {
    cc -std=c11 -Wall -Wextra -Werror -O1 -g -I. -Itests -I"$out" \
        -fsanitize=address,undefined -fprofile-instr-generate -fcoverage-mapping "$@"
}
build_host() {
    build_test -DBEAR_FRAME_DIR="\"$1\"" tests/test_bear_host.c host/bear_image.c \
        -framework CoreGraphics -framework ImageIO -framework CoreFoundation -o "$out/host"
}
build_host "$out/frames"
LLVM_PROFILE_FILE="$out/host.profraw" "$out/host"
if [ "${1:-}" != "--mock" ]; then
    [ -f bear/47.jpg ] || { echo "Missing the last of 48 bear frames"; exit 1; }
    for frame in bear/[0-9][0-9].jpg; do
        format=$(ffprobe -v error -select_streams v:0 -show_entries stream=width,height,pix_fmt,profile \
            -of csv=p=0 "$frame")
        [ "$format" = "Baseline,480,480,yuvj420p" ] || { echo "$frame has format $format"; exit 1; }
    done
    build_host "$PWD/bear"
    LLVM_PROFILE_FILE="$out/art.profraw" "$out/host" all
fi
build_test -I../../managed_components/espressif__esp_new_jpeg/include -pthread \
    tests/test_bear.c bear_image.c -o "$out/device"
for mode in normal single two failtask nolock nosignal exhausted failures reserve forward reverse turn interrupt; do
    LLVM_PROFILE_FILE="$out/$mode.profraw" "$out/device" "$mode"
done
xcrun llvm-profdata merge -sparse "$out"/*.profraw -o "$out/profile"
xcrun llvm-cov report "$out/device" -object "$out/host" -instr-profile="$out/profile" \
    bear_image.c host/bear_image.c
