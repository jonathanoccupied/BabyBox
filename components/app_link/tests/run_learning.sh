#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d "$PWD/tests/build-learning.XXXXXX")
trap 'rm -rf "$out"' EXIT
for name in esp_log esp_random esp_heap_caps; do
    printf '#include "test_learning_sdk.h"\n' > "$out/$name.h"
done
cc -std=c11 -Wall -Wextra -Werror -g -I. -Iinclude -Itests -I"$out" \
    -fsanitize=address,undefined -fprofile-instr-generate -fcoverage-mapping \
    tests/test_learning.c -o "$out/test"
(cd ../../tools/studio && python3 -B -c 'import lessons, sys
terms = list(lessons.ITEMS)[:9]
sys.stdout.buffer.write(lessons.pack(terms, reviews=terms[:1]))' > "$out/course.bin")
LLVM_PROFILE_FILE="$out/learning.profraw" "$out/test" "$out/course.bin" "$out/attempts.jsonl"
(cd ../../tools/studio && python3 -B - "$out" <<'PYTHON'
import json
from pathlib import Path
import sys
from learning import Learning

work = Path(sys.argv[1])
service = Learning(work)
events = [json.loads(line) for line in (work / "attempts.jsonl").read_text().splitlines()]
assert len(events) == 4 and events[0] == events[1]
assert [e["preview"] for e in events] == [True, True, True, False]
for event in events:
    assert service.record(b"test-only", event)
counts = service.summary(b"test-only")["counts"]
assert counts["independent"] == 2 and counts["helped"] == 1
assert counts["characters"] == 1 and counts["words"] == 1
assert not service.summary(b"another-device")["items"]
print("Toy JSON to isolated Studio SQLite, duplicate acknowledgment and owner separation PASS")
PYTHON
)
xcrun llvm-profdata merge -sparse "$out/learning.profraw" -o "$out/profile"
xcrun llvm-cov report "$out/test" -instr-profile="$out/profile" learning_link.c
