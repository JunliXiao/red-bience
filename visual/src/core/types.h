// 共用型別（輸出層、面板層與場景之間的合約，見 docs/DESIGN.md §3）。不含任何平台相關的東西。
#pragma once

#include <cstddef>
#include <cstdint>

// 調色盤編號：Cell.color 是調色盤索引。0 = 空白格、1 與 2 = 看板邊框與文字（每個場景都要填）、3 起由場景使用。
constexpr uint8_t PAL_NONE         = 0;
constexpr uint8_t PAL_PANEL_BORDER = 1;
constexpr uint8_t PAL_PANEL_TEXT   = 2;
constexpr uint8_t PAL_SCENE_0      = 3;
constexpr int     PAL_SIZE         = 64;            // 調色盤陣列長度（淡入淡出每個亮度檔位都要一個色位）

// 畫面上的一個格子。glyph：BMP 碼點（0 = 空白，不可是代理對 D800–DFFF）；color：調色盤索引。
struct Cell {
    uint16_t glyph = 0;
    uint8_t  color = PAL_NONE;
    bool operator==(const Cell& o) const { return glyph == o.glyph && color == o.color; }
    bool operator!=(const Cell& o) const { return !(*this == o); }
};

// 這個值不會出現在真正的畫面上（U+FFFF 是非字元）；把「上一幀」填滿它，下一幀就會整幀重畫
constexpr Cell INVALID_CELL = {0xFFFF, 0xFF};

// 半開區間 [x0,x1) × [y0,y1)；預設是空矩形
struct Rect {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool contains(int x, int y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; }
};

// 方向鍵的代碼：刻意放在字元範圍之外，才不會和一般按鍵撞在一起
enum Key : int { K_UP = 0x1000, K_DOWN, K_LEFT, K_RIGHT };

// 系統讀數：由平台層取樣，餵給中央看板顯示。
struct SysInfo {
    int cpuPercent = 0;   // 0 ~ 100
    int ramPercent = 0;   // 0 ~ 100
    int year = 1970, month = 1, day = 1;      // 本地時間
    int hour = 0, minute = 0, second = 0;
};

// 陣列長度（編譯期常數）：檔位與層數由參數陣列推導，不寫死數字（見 docs/DESIGN.md §7）。
template <typename T, std::size_t N>
constexpr int countOf(const T (&)[N]) { return static_cast<int>(N); }
