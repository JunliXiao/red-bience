// 雨滴的水花：近層的雨打在地面（畫面底部）或看板上緣時，彈起一兩顆小水珠（模型見 docs/DESIGN.md §6）。
// 只有邏輯，不管字元與顏色；由 Rain 場景使用。
#pragma once

#include <cstddef>
#include <vector>

#include "core/util.h"

// ---- 可調參數 ----
constexpr float SPLASH_GROUND_CHANCE = 1.0f;    // 打在地面的雨滴有多少比例會濺起水花（0 = 地面沒有水花）
constexpr float SPLASH_PANEL_CHANCE  = 1.0f;    // 打在看板上緣的
constexpr float SPLASH_SECOND_CHANCE = 0.6f;    // 除了第一顆水珠，再往另一側彈出第二顆的機會
constexpr float SPLASH_RISE_MIN = 5.0f;         // 彈起的初速（列／秒）；高度 = 初速² ÷ (2 × 重力)，約 0.3 ~ 1.1 列
constexpr float SPLASH_RISE_MAX = 10.0f;
constexpr float SPLASH_GRAVITY  = 45.0f;        // 列／秒²；停留時間 = 2 × 初速 ÷ 重力，約 0.2 ~ 0.45 秒
constexpr float SPLASH_SIDE_MIN = 2.0f;         // 往左右彈開的速度（格／秒）
constexpr float SPLASH_SIDE_MAX = 7.0f;
constexpr float SPLASH_WIND_FOLLOW = 0.25f;     // 再加上側風速度的幾倍

class RainSplash {
public:
    struct Droplet {
        float x = 0.0f;         // 欄（可超出畫面，畫的時候再判斷）
        float up = 0.0f;        // 離落點表面的高度（列）
        float vx = 0.0f, rise = 0.0f;
        int   base = 0;         // 落點表面所在的列；水珠在它上面
        bool  onPanel = false;  // 打在看板上緣的（要在看板之後補畫）
    };

    void clear() { droplets_.clear(); }
    const std::vector<Droplet>& droplets() const { return droplets_; }

    // 一滴雨打在第 x 欄、第 base 列的上緣。windVx：側風速度（格／秒，往右為正）
    void hit(float x, int base, bool onPanel, float windVx) {
        if (frand() >= (onPanel ? SPLASH_PANEL_CHANCE : SPLASH_GROUND_CHANCE)) return;
        const float side = frand() < 0.5f ? -1.0f : 1.0f;
        launch(x, base, onPanel, side, windVx);
        if (frand() < SPLASH_SECOND_CHANCE) launch(x, base, onPanel, -side, windVx);
    }

    void update(float dt) {
        for (std::size_t i = 0; i < droplets_.size();) {
            Droplet& d = droplets_[i];
            d.rise -= SPLASH_GRAVITY * dt;
            d.up += d.rise * dt;
            d.x += d.vx * dt;
            if (d.up > 0.0f) { ++i; continue; }
            d = droplets_.back();                       // 落回表面就消失
            droplets_.pop_back();
        }
    }

private:
    void launch(float x, int base, bool onPanel, float side, float windVx) {
        Droplet d;
        d.x = x;
        d.up = 0.1f;                                    // 從緊貼表面的地方開始
        d.vx = side * (SPLASH_SIDE_MIN + (SPLASH_SIDE_MAX - SPLASH_SIDE_MIN) * frand()) + SPLASH_WIND_FOLLOW * windVx;
        d.rise = SPLASH_RISE_MIN + (SPLASH_RISE_MAX - SPLASH_RISE_MIN) * frand();
        d.base = base;
        d.onPanel = onPanel;
        droplets_.push_back(d);
    }

    std::vector<Droplet> droplets_;
};
