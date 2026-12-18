#!/usr/bin/env bash
# 音效模組測試（ASan/UBSan）。用法：bash audio/tests/run.sh
set -u
cd "$(dirname "$0")/.."
BUILD="${BUILD_DIR:-build}"
mkdir -p "$BUILD"
fail=0
for t in tests/*_test.cpp; do
    name=$(basename "$t" .cpp)
    if ! "${CXX:-g++}" -std=c++17 -O1 -g -fsanitize=address,undefined -Iinclude -Isrc "$t" src/*.cpp -o "$BUILD/$name"; then
        echo "audio: $name  BUILD FAILED"; fail=1; continue
    fi
    if out=$("$BUILD/$name" 2>&1); then echo "audio: $name  ok  ($(echo "$out" | tail -1))"
    else echo "audio: $name  FAILED"; echo "$out" | tail -5 | sed 's/^/    /'; fail=1; fi
done
exit $fail
