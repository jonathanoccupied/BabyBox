#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p build-tests
d=components/app_hello
cc -std=c11 -g -O0 -Wall -Wextra -Werror -fsanitize=address,undefined -fprofile-instr-generate -fcoverage-mapping -I"$d" -Icomponents/app_link/include tests/test_reading.c "$d"/reading/*.c -o build-tests/test_reading
LLVM_PROFILE_FILE=build-tests/reading.profraw build-tests/test_reading
xcrun llvm-profdata merge -sparse build-tests/reading.profraw -o build-tests/reading.profdata
xcrun llvm-cov report build-tests/test_reading -instr-profile=build-tests/reading.profdata "$d"/reading/*.c
