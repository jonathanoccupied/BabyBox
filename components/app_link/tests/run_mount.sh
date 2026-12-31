#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d "$PWD/tests/build-mount.XXXXXX")
trap 'rm -rf "$out"' EXIT
idf=${IDF_PATH:-"$HOME/esp/esp-idf-7b9cc1ac"}
mkdir -p "$out/driver"
for name in sdkconfig esp_err esp_log esp_heap_caps esp_partition driver/spi_common driver/spi_master; do
    printf '#include "test_mount_sdk.h"\n' > "$out/$name.h"
done
# Exercise the real LittleFS parser on synthetic, read-only superblock pages.
lfs=../../managed_components/joltwallet__littlefs
for unit in littlefs/lfs lfs_config; do
    cc -std=gnu11 -g -Itests -I"$out" -I"$lfs/include" -DLFS_CONFIG=lfs_config.h \
       -fsanitize=address,undefined -c "$lfs/src/$unit.c" -o "$out/${unit##*/}.o"
done
# Compile against the actual pinned BDL, LittleFS, BSP and NAND API declarations.
build() {
    cc -std=gnu11 -Wall -Wextra -Werror -g -I. -Itests -I"$out" \
        -I"$idf/components/esp_blockdev/include" -I"$idf/components/esp_common/include" \
        -I../../managed_components/joltwallet__littlefs/include \
        -I../../managed_components/espressif__spi_nand_flash/include \
        -I../../../../submodule/esp-mosaico-bsp/components/esp-mosaico-bsp/include \
        -fsanitize=address,undefined -fprofile-instr-generate -fcoverage-mapping \
        "$@"
}
# Isolate failure injection to the adapter, retaining the real parser.
build -Dlfs_mount=test_lfs_mount -Dlfs_fs_stat=test_lfs_fs_stat -Dlfs_unmount=test_lfs_unmount \
    -c nand_mount.c -o "$out/adapter.o"
build tests/test_mount.c "$out/adapter.o" "$out/lfs.o" "$out/lfs_config.o" -o "$out/test"
for scenario in ctz no_psram low_psram ideas update larger_capacity smaller_capacity wrong_block_size bad_crc \
                one_block zero_on_disk zero_newer bad_newer_crc alloc_failure stat_error unmount_error zero_reported \
                occupied owned init_error size_error count_error wrong_page \
                empty huge read_error ro_error unknown regular_file wrong_total full \
                bad_used info_error unregister_error rw_error changed rw_unreg_error; do
    UBSAN_OPTIONS=halt_on_error=1 LLVM_PROFILE_FILE="$out/$scenario.profraw" "$out/test" "$scenario"
done
xcrun llvm-profdata merge -sparse "$out"/*.profraw -o "$out/profile"
xcrun llvm-cov report "$out/test" -instr-profile="$out/profile" nand_mount.c
