#!/usr/bin/env bash
# 音效模組測試（ASan/UBSan）。用法：bash audio/tests/run.sh
set -u
cd "$(dirname "$0")/.."
BUILD="${BUILD_DIR:-build}"
CXX="${CXX:-g++}"
mkdir -p "$BUILD"
fail=0

LINK="-pthread"
[ "$(uname)" = Darwin ] && LINK="$LINK -framework CoreFoundation -framework CoreAudio -framework AudioToolbox"

# miniaudio 的實作很大，只編一次（不加 sanitizer，也不是我們的程式碼）
if ! "$CXX" -std=c++17 -O1 -pthread -isystem third_party/miniaudio -c src/miniaudio_impl.cpp -o "$BUILD/miniaudio_impl.o"; then
    echo "audio: miniaudio BUILD FAILED"; exit 1
fi
SRCS=$(ls src/*.cpp | grep -v miniaudio_impl.cpp)

for t in tests/*_test.cpp; do
    name=$(basename "$t" .cpp)
    if ! "$CXX" -std=c++17 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined \
            -pthread -Iinclude -Isrc -isystem third_party/miniaudio "$t" $SRCS "$BUILD/miniaudio_impl.o" $LINK -o "$BUILD/$name"; then
        echo "audio: $name  BUILD FAILED"; fail=1; continue
    fi
    if out=$("$BUILD/$name" 2>&1); then echo "audio: $name  ok  ($(echo "$out" | tail -1))"
    else echo "audio: $name  FAILED"; echo "$out" | tail -5 | sed 's/^/    /'; fail=1; fi
done
exit $fail
