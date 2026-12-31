#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p build-tests
python3 tests/test_scene_tree.py
cc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Icomponents/app_hello tests/test_progress.c -o build-tests/progress
build-tests/progress
d=components/app_hello
cc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Itests/ui_stub -I"$d" tests/test_motion.c -o build-tests/motion
build-tests/motion
cc -std=c11 -g -O0 -Wall -Wextra -Werror -fsanitize=address,undefined -fprofile-instr-generate -fcoverage-mapping -I"$d" tests/test_toy.c "$d/scene.c" "$d/library.c" -lz -o build-tests/test_toy
LLVM_PROFILE_FILE=build-tests/toy.profraw build-tests/test_toy
xcrun llvm-profdata merge -sparse build-tests/toy.profraw -o build-tests/toy.profdata
xcrun llvm-cov report build-tests/test_toy -instr-profile=build-tests/toy.profdata "$d/scene.c" "$d/library.c"
cc -std=c11 -g -O0 -Wall -Wextra -Werror -fsanitize=address,undefined -fprofile-instr-generate -fcoverage-mapping -Itests/ui_stub -I"$d/include" -I"$d" tests/test_ui.c "$d"/lab/*.c "$d"/reading/*.c "$d/scene.c" "$d/app_hello.c" "$d/settings.c" "$d/settings_draw.c" "$d/activities.c" "$d/gallery.c" "$d/audio_rows.c" "$d/music_resume.c" "$d/captions/caption.c" -lz -o build-tests/test_ui
LLVM_PROFILE_FILE=build-tests/ui.profraw build-tests/test_ui
xcrun llvm-profdata merge -sparse build-tests/ui.profraw -o build-tests/ui.profdata
xcrun llvm-cov report build-tests/test_ui -instr-profile=build-tests/ui.profdata "$d/app_hello.c" "$d/settings.c" "$d/settings_draw.c" "$d/activities.c" "$d/gallery.c" "$d/audio_rows.c" "$d/music_resume.c" "$d/captions/caption.c" "$d/lab/story_view.c"
