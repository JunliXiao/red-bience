// 密度：三個場景共用的檔位，由外殼持有（和 Wind 一樣，見 docs/DESIGN.md），切換場景時不會重置。
// 各場景只保留「檔位 → 實際數量」的對照表；這裡只決定現在是疏、普通還是密。
#pragma once

#include "core/util.h"

constexpr int DENSITY_LEVELS = 3;          // 疏、普通、密。每個場景的對照表長度都要等於它（場景以 static_assert 檢查）
constexpr int DEFAULT_DENSITY_LEVEL = 1;   // 預設用「普通」

struct Density {
    int level = DEFAULT_DENSITY_LEVEL;     // 0 ~ DENSITY_LEVELS - 1

    // 處理 Z（減低）與 X（升高），到頭停住。回傳 true 表示這個鍵屬於密度（即使已經在邊界、沒有任何變化）
    bool handleKey(int key) {
        if (key != 'Z' && key != 'X') return false;
        level = stepLevel(level, key == 'X' ? +1 : -1, DENSITY_LEVELS);
        return true;
    }
};
