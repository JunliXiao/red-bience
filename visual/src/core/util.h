// 場景與輸出層共用的小工具：UTF-8 / 游標序列的字串組裝、隨機數、色碼。
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <string>

// 檔位 → 0 ~ 1 的相對位置；只有一檔（沒有可調的維度）時回傳 0.5
inline float levelFraction(int level, int count) {
    if (count <= 1) return 0.5f;
    return static_cast<float>(level) / static_cast<float>(count - 1);
}

// 檔位往上（delta = +1）或往下（-1）移一格，到頭就停住，不循環
inline int stepLevel(int level, int delta, int count) {
    return std::max(0, std::min(count - 1, level + delta));
}

// 密度鍵：Z 減低、X 升高；其他鍵回傳 0
inline int densityKeyDelta(int key) { return key == 'Z' ? -1 : (key == 'X' ? 1 : 0); }

// 把一個 BMP 碼點編成 UTF-8 附加到字串尾端
inline void appendUtf8(std::string& s, uint16_t cp) {
    if (cp < 0x80) {
        s += static_cast<char>(cp);
    } else if (cp < 0x800) {
        s += static_cast<char>(0xC0 | (cp >> 6));
        s += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        s += static_cast<char>(0xE0 | (cp >> 12));
        s += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        s += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

inline void appendInt(std::string& s, int v) {
    char buf[12];
    int n = 0;
    if (v <= 0) buf[n++] = '0';
    while (v > 0) { buf[n++] = static_cast<char>('0' + v % 10); v /= 10; }
    while (n > 0) s += buf[--n];
}

// 游標移到第 row 列、第 col 欄（都從 1 開始）
inline void appendCursorPos(std::string& s, int row, int col) {
    s += "\x1B[";
    appendInt(s, row);
    s += ';';
    appendInt(s, col);
    s += 'H';
}

// 0 ~ 1 之間的隨機浮點數
inline float frand() { return static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX); }

// 自帶完整屬性的前景色（xterm 256 色）：以 0 開頭先重置，不受前一格狀態影響（見 docs/DESIGN.md §3）。bold = true 時加粗。
inline std::string sgr256(int color256, bool bold) {
    std::string s = bold ? "\x1B[0;1;38;5;" : "\x1B[0;38;5;";
    appendInt(s, color256);
    s += 'm';
    return s;
}

// ---- xterm 256 色：把顏色按亮度比例調暗（淡入淡出用）----
struct Rgb { int r, g, b; };

// 16~255 是固定的（6×6×6 色立方 + 24 階灰階）；0~15 隨終端機設定而異，這裡用常見的近似值
inline Rgb xterm256ToRgb(int c) {
    static const int kLevels[6] = {0, 95, 135, 175, 215, 255};
    static const Rgb kSystem[16] = {{0, 0, 0}, {128, 0, 0}, {0, 128, 0}, {128, 128, 0}, {0, 0, 128}, {128, 0, 128},
                                    {0, 128, 128}, {192, 192, 192}, {128, 128, 128}, {255, 0, 0}, {0, 255, 0},
                                    {255, 255, 0}, {0, 0, 255}, {255, 0, 255}, {0, 255, 255}, {255, 255, 255}};
    if (c >= 232) { const int v = 8 + (c - 232) * 10; return {v, v, v}; }
    if (c >= 16) { const int i = c - 16; return {kLevels[i / 36], kLevels[(i / 6) % 6], kLevels[i % 6]}; }
    return kSystem[c < 0 ? 0 : c];
}

// 找最接近的 256 色編號（色立方與灰階各找一個，取距離較小的；很暗的顏色多半會落在灰階）
inline int rgbToXterm256(Rgb c) {
    static const int kLevels[6] = {0, 95, 135, 175, 215, 255};
    auto nearestLevel = [](int v) {
        int best = 0;
        for (int i = 1; i < 6; ++i)
            if (std::abs(v - kLevels[i]) < std::abs(v - kLevels[best])) best = i;
        return best;
    };
    const int ri = nearestLevel(c.r), gi = nearestLevel(c.g), bi = nearestLevel(c.b);
    const int cubeIdx = 16 + 36 * ri + 6 * gi + bi;
    const int dr = c.r - kLevels[ri], dg = c.g - kLevels[gi], db = c.b - kLevels[bi];
    const int cubeDist = dr * dr + dg * dg + db * db;

    const int avg = (c.r + c.g + c.b) / 3;
    const int step = std::max(0, std::min(23, (avg - 8 + 5) / 10));   // 四捨五入到最近的灰階
    const int gv = 8 + 10 * step;
    const int grayDist = (c.r - gv) * (c.r - gv) + (c.g - gv) * (c.g - gv) + (c.b - gv) * (c.b - gv);
    return grayDist < cubeDist ? 232 + step : cubeIdx;
}

// 把 color（xterm 256 色編號）調成原亮度的 factor 倍（0 ~ 1）。factor >= 1 時原樣回傳。
inline int fadeXterm256(int color, float factor) {
    if (factor >= 1.0f) return color;
    if (factor < 0.0f) factor = 0.0f;
    const Rgb c = xterm256ToRgb(color);
    return rgbToXterm256({static_cast<int>(static_cast<float>(c.r) * factor + 0.5f),
                          static_cast<int>(static_cast<float>(c.g) * factor + 0.5f),
                          static_cast<int>(static_cast<float>(c.b) * factor + 0.5f)});
}
