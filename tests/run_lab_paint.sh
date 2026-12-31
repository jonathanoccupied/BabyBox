#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p build-tests
d=components/app_hello
cc -std=c11 -g -O0 -Wall -Wextra -Werror -fsanitize=address,undefined \
    -fprofile-instr-generate -fcoverage-mapping -I"$d" \
    tests/test_lab_paint.c "$d"/lab/art.c "$d"/lab/paint.c "$d"/lab/family_art.c "$d"/lab/physics.c "$d"/lab/levels.c "$d"/reading/ink.c "$d"/lab/*_world.c -lm \
    -o build-tests/test_lab_paint
LLVM_PROFILE_FILE=build-tests/lab-paint.profraw build-tests/test_lab_paint
xcrun llvm-profdata merge -sparse build-tests/lab-paint.profraw -o build-tests/lab-paint.profdata
xcrun llvm-cov report build-tests/test_lab_paint -instr-profile=build-tests/lab-paint.profdata \
    "$d"/lab/art.c "$d"/lab/paint.c "$d"/lab/family_art.c
