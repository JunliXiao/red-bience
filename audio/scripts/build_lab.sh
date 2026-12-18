#!/usr/bin/env bash
# 單獨編譯 audio_lab 與 render_wav（不需要編譯整支動畫）。輸出：audio/build/audio_lab、audio/build/render_wav
# 用法：bash audio/scripts/build_lab.sh
set -eu
cd "$(dirname "$0")/.."
CXX="${CXX:-c++}"
mkdir -p build
LINK="-pthread"
[ "$(uname)" = Darwin ] && LINK="$LINK -framework CoreFoundation -framework CoreAudio -framework AudioToolbox"
[ -f build/miniaudio_impl.o ] || "$CXX" -std=c++17 -O2 -pthread -isystem third_party/miniaudio -c src/miniaudio_impl.cpp -o build/miniaudio_impl.o
SRCS=$(ls src/*.cpp | grep -v miniaudio_impl.cpp)
"$CXX" -std=c++17 -O2 -Wall -Wextra -Iinclude -Isrc -isystem third_party/miniaudio tests/audio_lab.cpp $SRCS build/miniaudio_impl.o $LINK -o build/audio_lab
"$CXX" -std=c++17 -O2 -Wall -Wextra -Iinclude -Isrc tests/render_wav.cpp src/ambience_mixer.cpp -o build/render_wav
echo "Done: audio/build/audio_lab  audio/build/render_wav"
