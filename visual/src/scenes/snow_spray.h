// 陣風吹雪：陣風來時，把積雪的表層吹起，往下風處飄一段再落下（模型見 docs/DESIGN.md §6）。
// 地面的貼著雪面飄；看板上的先沿著看板飄，飄出邊緣就一路落到地面。
// 只搬動積雪，總量不變。只有邏輯，不管字元與顏色；由 Snow 場景使用。
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "core/util.h"
#include "scenes/panel_snow.h"
#include "scenes/snow_ground.h"

// ---- 可調參數 ----
constexpr float SPRAY_RATE       = 0.75f;   // 吹起的多寡：每欄每秒幾粒（再乘上陣風強度與積雪高度佔上限的比例）
constexpr float SPRAY_MIN_ROWS   = 0.5f;    // 積雪不到這個高度（列）就吹不起來
constexpr float SPRAY_GRAIN_ROWS = 0.12f;   // 一粒帶走多少積雪（列）
constexpr float SPRAY_RISE_MIN   = 3.0f;    // 揚起的初速（列／秒）；高度 = 初速² ÷ (2 × 重力)，約 0.5 ~ 2.5 列
constexpr float SPRAY_RISE_MAX   = 7.0f;
constexpr float SPRAY_GRAVITY    = 10.0f;   // 落回雪面的加速度（列／秒²）
constexpr float SPRAY_FALL_MAX   = 7.0f;    // 落下的最快速度（列／秒）：從看板飄出去的細雪不會越掉越快
constexpr float SPRAY_FOLLOW_MIN = 0.4f;    // 橫向速度是側風的幾倍；貼地比空中慢，每粒略有不同
constexpr float SPRAY_FOLLOW_MAX = 0.8f;
// 看板上的雪不多，每粒帶走得少一些，常有陣風時才不會被吹光
constexpr float SPRAY_PANEL_RATE       = 0.5f;    // 同 SPRAY_RATE
constexpr float SPRAY_PANEL_GRAIN_ROWS = 0.04f;   // 同 SPRAY_GRAIN_ROWS

class SnowSpray {
public:
    struct Grain {
        float x = 0.0f;        // 欄（0 ~ 寬度，橫向環繞）
        float up = 0.0f;       // 離畫面底部的高度（列）
        float rise = 0.0f;     // 垂直速度（列／秒，往上為正）
        float follow = 0.0f;   // 橫向速度 ÷ 側風速度
        float amount = 0.0f;   // 帶著多少積雪
    };

    void clear() { grains_.clear(); debt_ = panelDebt_ = 0.0f; }
    const std::vector<Grain>& grains() const { return grains_; }

    // windVx：近層的側風速度（格／秒，往右為正）；gust：陣風多加的風力比例（0 = 沒有陣風，不會吹起新的）
    void update(float dt, float windVx, float gust, SnowGround& ground, PanelSnow& panel, int w, int h) {
        if (w <= 0 || ground.maxRows() <= 0.0f) return;

        const float width = static_cast<float>(w);
        const float edge = static_cast<float>(h - panel.base());   // 看板上緣離畫面底部的高度
        for (std::size_t i = 0; i < grains_.size();) {
            Grain& g = grains_[i];
            const float before = g.up;
            g.rise = std::max(-SPRAY_FALL_MAX, g.rise - SPRAY_GRAVITY * dt);
            g.up += g.rise * dt;
            g.x = std::fmod(g.x + windVx * g.follow * dt, width);
            if (g.x < 0.0f) g.x += width;
            const int col = column(g, w);
            // 原本就在看板上緣以下的，從看板後面通過
            const bool onPanel = panel.covers(col) && before >= edge && g.up <= edge + panel.rows(col);
            if (g.rise < 0.0f && (onPanel || g.up <= ground.rows(col))) {   // 落回雪面
                if (onPanel) panel.put(col, g.amount);
                else ground.put(col, g.amount);
                g = grains_.back();
                grains_.pop_back();
            } else {
                ++i;
            }
        }

        if (gust <= 0.0f) { debt_ = panelDebt_ = 0.0f; return; }             // 沒有陣風時不消耗亂數
        debt_ += SPRAY_RATE * gust * width * dt;
        for (; debt_ >= 1.0f; debt_ -= 1.0f) {
            Grain g;
            g.x = frand() * width;
            const int col = column(g, w);
            const float rows = ground.rows(col);
            // 越高的地方越容易被吹起
            if (rows < SPRAY_MIN_ROWS || frand() * ground.maxRows() > rows) continue;
            launch(g, rows, ground.take(col, SPRAY_GRAIN_ROWS));
        }
        const float panelWidth = static_cast<float>(panel.right() - panel.left());
        panelDebt_ += SPRAY_PANEL_RATE * gust * panelWidth * dt;
        for (; panelDebt_ >= 1.0f; panelDebt_ -= 1.0f) {
            Grain g;
            g.x = static_cast<float>(panel.left()) + frand() * panelWidth;
            const int col = static_cast<int>(std::floor(g.x));
            if (col < 0 || col >= w || !panel.covers(col)) continue;   // 視窗比看板窄時，畫面外的不算
            const float rows = panel.rows(col);
            if (rows < SPRAY_MIN_ROWS || frand() * PANEL_SNOW_MAX_ROWS > rows) continue;
            launch(g, edge + rows, panel.take(col, SPRAY_PANEL_GRAIN_ROWS));
        }
    }

    static int column(const Grain& g, int w) {
        const int c = static_cast<int>(g.x);
        return c >= w ? w - 1 : c;                              // 浮點誤差：x 可能剛好等於寬度
    }

private:
    void launch(Grain& g, float up, float amount) {
        g.up = up;
        g.rise = SPRAY_RISE_MIN + (SPRAY_RISE_MAX - SPRAY_RISE_MIN) * frand();
        g.follow = SPRAY_FOLLOW_MIN + (SPRAY_FOLLOW_MAX - SPRAY_FOLLOW_MIN) * frand();
        g.amount = amount;
        grains_.push_back(g);
    }

    std::vector<Grain> grains_;
    float debt_ = 0.0f, panelDebt_ = 0.0f;   // 累積到 1 就吹起一粒，數量因此和幀率無關
};
