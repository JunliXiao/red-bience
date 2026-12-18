// 風：Rain、Snow 共用的狀態，由外殼持有、以參考傳給需要風的場景（模型見 docs/DESIGN.md §6）。
// 側風風速的固定值在 wind.cpp 開頭。
#pragma once

struct Wind {
    int   dir = 0;     // -1 吹向左，0 無風，+1 吹向右
    float cur = 0.0f;  // 目前實際的風向比例（-1 ~ +1），朝 dir 緩動

    // 目前的側風風速（公尺／秒，帶正負號，往右為正）
    float speedMps() const;

    // 每幀呼叫一次。指數趨近：不論幀率，轉向所需的時間都一樣，整片雨雪不會瞬間換斜率
    void step(float dt);

    // 處理方向鍵（只認 ← →）。回傳 true 表示這個鍵屬於風（即使已經在邊界、沒有任何變化）
    bool handleKey(int key);
};
