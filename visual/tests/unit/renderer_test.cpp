#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <memory>
#include <string>
#include <vector>
#include "core/renderer.cpp"
#include "core/info_panel.cpp"
static int count(const std::string& s, const std::string& sub) { int n = 0; for (size_t p = s.find(sub); p != std::string::npos; p = s.find(sub, p + sub.size())) ++n; return n; }
int main() {
    const char* pal[PAL_SIZE] = {}; pal[1] = "\x1B[31m"; pal[2] = "\x1B[32m";
    Renderer r; r.resize(10, 3);
    // 1. 第一幀：整幀重畫（所有格子都和「無效」的上一幀不同）
    Cell* g = r.beginFrame();
    g[0] = Cell{'A', 1}; g[1] = Cell{'B', 1}; g[2] = Cell{0xFF71, 2};   // 同一列相鄰三格，最後一個是半形片假名
    std::string f1 = r.present(pal);
    printf("frame1 length=%zu, cursor moves=%d, color switches=%d\n", f1.size(), count(f1, "H"), count(f1, "\x1B[31m") + count(f1, "\x1B[32m"));
    assert(f1.rfind("\x1B[?2026h", 0) == 0 && f1.find("\x1B[?2026l") != std::string::npos);   // 同步更新包住整幀
    assert(f1.find("\xEF\xBD\xB1") != std::string::npos);                                       // ｱ 以 UTF-8 輸出
    assert(count(f1, "\x1B[31m") == 1);                                                         // 同色的相鄰兩格只設一次色
    // 2. 第二幀內容完全相同：回傳空字串（外殼不會有任何系統呼叫）
    g = r.beginFrame(); g[0] = Cell{'A', 1}; g[1] = Cell{'B', 1}; g[2] = Cell{0xFF71, 2};
    assert(r.present(pal).empty());
    // 3. 只改一格：只輸出那一格（一次游標定位 + 一個字元）
    g = r.beginFrame(); g[0] = Cell{'A', 1}; g[1] = Cell{'C', 1}; g[2] = Cell{0xFF71, 2};
    std::string f3 = r.present(pal);
    printf("one cell changed: %zu bytes -> %s\n", f3.size(), f3.c_str() + 8);
    assert(count(f3, "H") == 1 && f3.find("C") != std::string::npos && f3.find("A") == std::string::npos);
    // 4. invalidate()：內容不變也整幀重畫（切換場景 / 換主題時用）
    g = r.beginFrame(); g[0] = Cell{'A', 1}; g[1] = Cell{'C', 1}; g[2] = Cell{0xFF71, 2};
    r.invalidate();
    assert(!r.present(pal).empty());
    // 5. 縮放後整幀重畫，且格子數正確
    r.resize(4, 2); g = r.beginFrame(); g[7] = Cell{'Z', 2};
    std::string f5 = r.present(pal);
    assert(count(f5, "H") >= 1 && f5.find("Z") != std::string::npos);

    // InfoPanel：讀數由外部餵入，不碰任何系統 API
    InfoPanel panel; SysInfo info; info.cpuPercent = 37; info.ramPercent = 100; info.year = 2026; info.month = 11; info.day = 26; info.hour = 9; info.minute = 5; info.second = 3;
    Rect rect = panel.refresh(80, 24, info);
    printf("panel reserved rect: [%d,%d) x [%d,%d)\n", rect.x0, rect.x1, rect.y0, rect.y1);
    assert(rect.x1 - rect.x0 == 28 && rect.y1 - rect.y0 == 9);                 // 26x7 加四周各 1 格留白
    std::vector<Cell> grid(80 * 24); panel.draw(grid.data(), 80, 24);
    std::string text; for (int y = rect.y0 + 1; y < rect.y1 - 1; ++y) { for (int x = rect.x0 + 1; x < rect.x1 - 1; ++x) { uint16_t gl = grid[y * 80 + x].glyph; text += gl ? char(gl) : ' '; } text += '\n'; }
    printf("%s", text.c_str());
    assert(text.find("2026-11-26  09:05:03") != std::string::npos);
    assert(text.find("CPU [###.......]  37%") != std::string::npos && text.find("RAM [##########] 100%") != std::string::npos);
    panel.toggle(); Rect hidden = panel.refresh(80, 24, info);
    assert(hidden.x1 == hidden.x0 && !hidden.contains(40, 12));
    puts("Renderer / InfoPanel (no Win32): all asserts passed");
}
