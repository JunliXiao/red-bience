#!/usr/bin/env bash
# 回歸測試：用假的 Win32 環境編譯並執行完整程式，依 scenarios.txt 跑各情境，
# 把輸出的 sha256 與 expected.sha256 比對。用法：bash visual/tests/golden/run_golden.sh [--update]
set -u
cd "$(dirname "$0")/../.."
OUT="${BUILD_DIR:-build}/golden"
mkdir -p "$OUT"

g++ -std=c++17 -O1 -Itests/golden/fake_win32 -Isrc -I../audio/include $(find src -name '*.cpp' ! -name 'platform_posix.cpp') \
    tests/golden/audio_stub.cpp tests/golden/fake_win32/fake_win32.cpp -o "$OUT/matrix_fake" || { echo "golden: build failed"; exit 1; }

EXPECTED=tests/golden/expected.sha256
NEW="$OUT/actual.sha256"; : > "$NEW"
while IFS='|' read -r name keys sizes; do
    [[ -z "$name" || "$name" == \#* ]] && continue
    KEYS="$keys" SIZES="$sizes" "$OUT/matrix_fake" > "$OUT/$name.out" 2>/dev/null
    [[ -s "$OUT/$name.out" ]] || { echo "golden: $name produced no output (program failed to run?)"; exit 1; }
    echo "$(sha256sum "$OUT/$name.out" | cut -d' ' -f1)  $name" >> "$NEW"
done < tests/golden/scenarios.txt

if [[ "${1:-}" == "--update" ]]; then
    cp "$NEW" "$EXPECTED"; echo "golden: expected outputs updated ($(wc -l < "$EXPECTED") scenarios)"; exit 0
fi
if diff -u "$EXPECTED" "$NEW" > "$OUT/diff.txt"; then
    echo "golden: all $(wc -l < "$NEW") scenarios match"
else
    echo "golden: MISMATCH"; grep '^[-+][0-9a-f]' "$OUT/diff.txt" | sed 's/^/  /'; exit 1
fi
