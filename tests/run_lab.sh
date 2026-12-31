#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p build-tests
d=components/app_hello/lab
cc -std=c11 -g -O0 -Wall -Wextra -Werror -fsanitize=address,undefined \
    -fprofile-instr-generate -fcoverage-mapping -I"$d" tests/test_lab.c \
    "$d/game.c" "$d/family.c" "$d/physics.c" "$d/levels.c" "$d"/*_world.c "$d"/art.c "$d"/../reading/ink.c -lm -o build-tests/test_lab
LLVM_PROFILE_FILE=build-tests/lab.profraw build-tests/test_lab
xcrun llvm-profdata merge -sparse build-tests/lab.profraw -o build-tests/lab.profdata
xcrun llvm-cov report build-tests/test_lab -instr-profile=build-tests/lab.profdata "$d/game.c" "$d/physics.c" "$d/levels.c"
cc -std=c11 -g -O0 -Wall -Wextra -Werror -fsanitize=address,undefined \
    -fprofile-instr-generate -fcoverage-mapping -I"$d" tests/test_family.c \
    "$d/game.c" "$d/family.c" "$d/physics.c" "$d/levels.c" "$d"/*_world.c "$d"/art.c "$d"/../reading/ink.c -lm -o build-tests/test_family
LLVM_PROFILE_FILE=build-tests/family.profraw build-tests/test_family
xcrun llvm-profdata merge -sparse build-tests/family.profraw -o build-tests/family.profdata
xcrun llvm-cov report build-tests/test_family -instr-profile=build-tests/family.profdata "$d/family.c"
