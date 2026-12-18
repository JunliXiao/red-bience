#!/usr/bin/env bash
# 跑全部測試：單元測試（ASAN/UBSAN）＋回歸。需要 Linux / WSL / MSYS2 與 g++。
# 用法：bash visual/tests/run.sh            全部
#       bash visual/tests/run.sh --update   重新產生回歸的預期輸出（只在確定行為改變是預期內的時候用）
set -u
cd "$(dirname "$0")/.."
BUILD="${BUILD_DIR:-build}"   # 編譯輸出目錄；放在不能執行檔案的磁碟上時，用 BUILD_DIR=/tmp/xxx 指定
export BUILD_DIR="$BUILD"
mkdir -p "$BUILD/unit"
fail=0

for t in tests/unit/*.cpp; do
    name=$(basename "$t" .cpp)
    if ! g++ -std=c++17 -O1 -g -fsanitize=address,undefined -Isrc -I../audio/include "$t" -o "$BUILD/unit/$name"; then
        echo "unit: $name  BUILD FAILED"; fail=1; continue
    fi
    if out=$("$BUILD/unit/$name" 2>&1); then
        echo "unit: $name  ok  ($(echo "$out" | tail -1))"
    else
        echo "unit: $name  FAILED"; echo "$out" | tail -5 | sed 's/^/    /'; fail=1
    fi
done

bash tests/golden/run_golden.sh "${1:-}" || fail=1

[[ $fail == 0 ]] && echo "ALL TESTS PASSED" || { echo "SOME TESTS FAILED"; exit 1; }
