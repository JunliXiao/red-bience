// 風：Rain、Snow 共用的狀態，由外殼持有、以參考傳給需要風的場景（模型見 docs/DESIGN.md §6）。
// 側風風速與陣風的參數在 wind.cpp 開頭。
#pragma once

#include <cstdint>

struct Wind {
    int   dir = 0;     // -1 吹向左，0 無風，+1 吹向右
    float cur = 0.0f;  // 目前實際的風向比例（-1 ~ +1），朝 dir 緩動

    float gust = 0.0f; // 陣風目前多加的風力比例（0 = 沒有陣風）；只加強，不改變方向

    // 目前的側風風速（公尺／秒，帶正負號，往右為正），含陣風。
    // gustScale：場景對陣風的反應倍率（只放大陣風，不影響平常風力）
    float speedMps(float gustScale = 1.0f) const;

    // 每幀呼叫一次。指數趨近：不論幀率，轉向所需的時間都一樣，整片雨雪不會瞬間換斜率。
    // 有風時還會不定時吹起一陣陣風；無風（dir == 0）時不會起新的陣風
    void step(float dt);

    // 設定陣風的亂數種子（不設就是固定序列）
    void seedGusts(std::uint32_t seed) { rng_ = seed; }

    // 處理方向鍵（只認 ← →）。已經吹向某一邊時再按同方向，會主動吹起一陣陣風（見 requestGust）。
    // 回傳 true 表示這個鍵屬於風（即使已經在邊界、沒有任何變化）
    bool handleKey(int key);

private:
    void  push(int d);
    void  requestGust();
    void  startGust(float elapsed);
    void  stepGust(float dt);
    float randRange(float lo, float hi);

    // 陣風用自己的亂數，不動用 std::rand()，粒子的亂數序列才不會因為陣風而改變
    std::uint32_t rng_ = 0;
    bool  waiting_ = false;    // 正在倒數下一陣
    float wait_ = 0.0f;        // 距離下一陣的秒數
    bool  blowing_ = false;    // 正在吹
    float rest_ = 0.0f;        // 一陣結束後，還要幾秒才能主動觸發
    float gustTime_ = 0.0f;    // 這一陣已經吹了幾秒
    float gustPeak_ = 0.0f;    // 這一陣的峰值
    float gustFall_ = 0.0f;    // 這一陣從峰值退去要幾秒
};
