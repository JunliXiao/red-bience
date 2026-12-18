#!/usr/bin/env bash
# macOS 建置（Windows 用 build.bat）。自動收集 visual/src/、audio/src/ 下除了 Windows 平台層以外的所有 .cpp。
# 用法：bash build.sh      輸出：build/matrix
set -eu
cd "$(dirname "$0")"
mkdir -p build
"${CXX:-c++}" -O3 -std=c++17 -Wall -Wextra -Ivisual/src -Iaudio/include \
    $(find visual/src audio/src -name '*.cpp' ! -name 'platform_win32.cpp') \
    -o build/matrix
echo "Done: build/matrix"
