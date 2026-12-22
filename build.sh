#!/usr/bin/env bash
# macOS 建置（Windows 用 build.bat）。自動收集 visual/src/、audio/src/ 下除了 Windows 平台層以外的所有 .cpp。
# 用法：bash build.sh      輸出：build/red-bience
set -eu
cd "$(dirname "$0")"
mkdir -p build
FRAMEWORKS=""
[ "$(uname)" = Darwin ] && FRAMEWORKS="-framework CoreFoundation -framework CoreAudio -framework AudioToolbox -framework Carbon"
"${CXX:-c++}" -O3 -std=c++17 -Wall -Wextra -pthread -Ivisual/src -Iaudio/include -Iaudio/src -isystem audio/third_party/miniaudio \
    $(find visual/src audio/src -name '*.cpp' ! -name 'platform_win32.cpp') \
    $FRAMEWORKS -o build/red-bience
echo "Done: build/red-bience"
