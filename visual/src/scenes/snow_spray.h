// 陣風吹雪：陣風來時，把地面積雪的表層吹起，貼著雪面往下風處飄一小段再落下（模型見 docs/DESIGN.md §6）。
// 只搬動積雪，總量不變。只有邏輯，不管字元與顏色；由 Snow 場景使用。
#pragma once

#include <cmath>
#include <cstddef>
#include <vector>

#include "core/util.h"
#include "scenes/snow_ground.h"

// ---- 可調參數 ----
constexpr float SPRAY_RATE       = 0.75f;   // 吹起的多寡：每欄每秒幾粒（再乘上陣風強度與積雪高度佔上限的比例）
constexpr float SPRAY_MIN_ROWS   = 0.5f;    // 積雪不到這個高度（列）就吹不起來
constexpr float SPRAY_GRAIN_ROWS = 0.12f;   // 一粒帶走多少積雪（列）
constexpr float SPRAY_RISE_MIN   = 3.0f;    // 揚起的初速（列／秒）；高度 = 初速² ÷ (2 × 重力)，約 0.5 ~ 2.5 列
constexpr float SPRAY_RISE_MAX   = 7.0f;
constexpr float SPRAY_GRAVITY    = 10.0f;   // 落回雪面的加速度（列／秒²）
constexpr float SPRAY_FOLLOW_MIN = 0.4f;    // 橫向速度是側風的幾倍；貼地比空中慢，每粒略有不同
constexpr float SPRAY_FOLLOW_MAX = 0.8f;

class SnowSpray {
public:
    struct Grain {
        float x = 0.0f;        // 欄（0 ~ 寬度，橫向環繞）
        float up = 0.0f;       // 離畫面底部的高度（列）
        float rise = 0.0f;     // 垂直速度（列／秒，往上為正）
        float follow = 0.0f;   // 橫向速度 ÷ 側風速度
        float amount = 0.0f;   // 帶著多少積雪
    };

    void clear() { grains_.clear(); debt_ = 0.0f; }
    const std::vector<Grain>& grains() const { return grains_; }

    // windVx：近層的側風速度（格／秒，往右為正）；gust：陣風多加的風力比例（0 = 沒有陣風，不會吹起新的）
    void update(float dt, float windVx, float gust, SnowGround& ground, int w) {
        if (w <= 0 || ground.maxRows() <= 0.0f) return;

        const float width = static_cast<float>(w);
        for (std::size_t i = 0; i < grains_.size();) {
            Grain& g = grains_[i];
            g.rise -= SPRAY_GRAVITY * dt;
            g.up += g.rise * dt;
            g.x = std::fmod(g.x + windVx * g.follow * dt, width);
            if (g.x < 0.0f) g.x += width;
            const int col = column(g, w);
            if (g.rise < 0.0f && g.up <= ground.rows(col)) {    // 落回雪面
                ground.put(col, g.amount);
                g = grains_.back();
                grains_.pop_back();
            } else {
                ++i;
            }
        }

        if (gust <= 0.0f) { debt_ = 0.0f; return; }             // 沒有陣風時不消耗亂數
        debt_ += SPRAY_RATE * gust * width * dt;
        for (; debt_ >= 1.0f; debt_ -= 1.0f) {
            Grain g;
            g.x = frand() * width;
            const int col = column(g, w);
            const float rows = ground.rows(col);
            // 越高的地方越容易被吹起
            if (rows < SPRAY_MIN_ROWS || frand() * ground.maxRows() > rows) continue;
            g.up = rows;
            g.rise = SPRAY_RISE_MIN + (SPRAY_RISE_MAX - SPRAY_RISE_MIN) * frand();
            g.follow = SPRAY_FOLLOW_MIN + (SPRAY_FOLLOW_MAX - SPRAY_FOLLOW_MIN) * frand();
            g.amount = ground.take(col, SPRAY_GRAIN_ROWS);
            grains_.push_back(g);
        }
    }

    static int column(const Grain& g, int w) {
        const int c = static_cast<int>(g.x);
        return c >= w ? w - 1 : c;                              // 浮點誤差：x 可能剛好等於寬度
    }

private:
    std::vector<Grain> grains_;
    float debt_ = 0.0f;   // 累積到 1 就吹起一粒，數量因此和幀率無關
};
