// 輸出層：格子網格與差異比對（見 docs/DESIGN.md §2、§3）。
// 只「產生」要輸出的字串，由外殼交給平台層寫出，不碰任何平台 API。
#pragma once

#include <string>
#include <vector>

#include "core/types.h"

class Renderer {
public:
    // 視窗大小改變：重新配置，並讓下一幀整幀重畫
    void resize(int w, int h);

    // 格子內容沒變、但「索引對應到的顏色或字」變了（切換場景、換主題）時呼叫：下一幀整幀重畫
    void invalidate();

    // 開始新的一幀：回傳已清成空白的格子陣列（w×h，列優先）
    Cell* beginFrame();

    // 和上一幀比對，回傳這一幀要輸出的字串（只含有變的格子）；沒有任何變化時回傳空字串。
    // 回傳的參照指向內部緩衝，下次呼叫 present() 之前有效。
    const std::string& present(const char* const* palette);

private:
    int w_ = 0, h_ = 0;
    std::vector<Cell> cur_;   // 這一幀每格該顯示的內容
    std::vector<Cell> prev_;  // 上一幀實際顯示在螢幕上的內容
    std::string frame_;
};
