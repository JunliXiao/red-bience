// 地面積雪：每一欄記一個高度（列），雪花落地就加高，太陡就往低處滑，並隨時間緩慢融化（模型見 docs/DESIGN.md §6）。
// 只有邏輯，不管字元與顏色；由 Snow 場景使用。左右相連（和雪花的橫向環繞一致）。
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "core/util.h"

// ---- 可調參數 ----
// 各密度檔位（疏 → 密）一開始每分鐘平均積幾列。刻意和雪花數量脫鉤：每片雪的份量由此反推，
// 雪再密，地面的變化也不會快到搶眼
constexpr float GROUND_ROWS_PER_MINUTE[] = {0.25f, 0.4f, 0.6f};
constexpr float GROUND_MAX_FRACTION = 0.25f;        // 高度上限佔畫面高度的比例；越接近上限積得越慢。融化速度由此反推
constexpr int   GROUND_MIN_WINDOW_ROWS = 16;        // 視窗比這個矮就不積雪
constexpr float GROUND_MAX_SLOPE    = 0.25f;        // 相鄰兩欄的高度差超過這個值（列）就開始滑落；0.5 約為視覺上的 45 度
constexpr float GROUND_SLIDE_RATE   = 3.0f;         // 滑落的快慢（每秒移動超出部分的幾倍）
constexpr float GROUND_DRIFT        = 0.45f;        // 各處積雪快慢的差異（0 = 完全平均），形成平緩的雪丘
constexpr float GROUND_DRIFT_COLUMNS = 45.0f;       // 雪丘的大致間距（欄）
constexpr float GROUND_SHOWN_STEP    = 0.2f;         // 高度和畫面上的差超過這個值（列）才更新畫面，字元才不會在交界處來回跳

constexpr int GROUND_LEVELS = countOf(GROUND_ROWS_PER_MINUTE);

class SnowGround {
public:
    // 清空積雪。phase（0 ~ 1）決定雪丘的位置。
    // 融化的時間常數 = 最密時積到上限所需的時間：積雪慢慢趨於穩定，雪越密越高
    void resize(int w, int h, float phase) {
        cap_ = h >= GROUND_MIN_WINDOW_ROWS ? static_cast<float>(h) * GROUND_MAX_FRACTION : 0.0f;
        meltSeconds_ = std::max(1.0f, cap_ / GROUND_ROWS_PER_MINUTE[GROUND_LEVELS - 1] * 60.0f);
        rows_.assign(static_cast<std::size_t>(std::max(0, w)), 0.0f);
        flow_.assign(rows_.size(), 0.0f);
        shown_.assign(rows_.size(), 0.0f);
        drift_.assign(rows_.size(), 1.0f);
        // 兩個不同波長的起伏相加；整數個波，左右才接得起來
        constexpr float TWO_PI = 6.28318531f;
        const float n1 = std::max(1.0f, std::round(static_cast<float>(w) / GROUND_DRIFT_COLUMNS));
        const float n2 = 2.0f * n1 + 1.0f;
        for (std::size_t x = 0; x < rows_.size(); ++x) {
            const float t = TWO_PI * static_cast<float>(x) / static_cast<float>(w);
            drift_[x] = 1.0f + GROUND_DRIFT * (0.65f * std::sin(n1 * t + TWO_PI * phase) +
                                               0.35f * std::sin(n2 * t + TWO_PI * 2.7f * phase));
        }
    }

    // 第 x 欄的積雪高度（列）
    float rows(int x) const { return rows_[static_cast<std::size_t>(x)]; }
    // 畫面上該顯示的高度：變化夠大才跟上 rows()，差距不超過 GROUND_SHOWN_STEP
    float shownRows(int x) const { return shown_[static_cast<std::size_t>(x)]; }
    float maxRows() const { return cap_; }

    // 一片雪落在第 x 欄。amount = 這片雪的總量（列），一半落在當欄、左右各四分之一
    void land(int x, float amount) {
        if (cap_ <= 0.0f) return;
        spread(x, amount, [this](std::size_t i, float a) {
            const float full = rows_[i] / cap_;
            rows_[i] = std::min(cap_, rows_[i] + a * drift_[i] * (1.0f - full * full * full * full));
            return a;
        });
    }

    // 從第 x 欄附近拿走 / 放回一些積雪（陣風吹雪用），份量的分法和落雪相同，但不受雪丘與上限的快慢影響。
    // take 回傳實際拿走的量：不夠時拿到見底為止
    float take(int x, float amount) {
        return spread(x, amount, [this](std::size_t i, float a) { const float t = std::min(rows_[i], a); rows_[i] -= t; return t; });
    }
    void put(int x, float amount) {
        spread(x, amount, [this](std::size_t i, float a) { rows_[i] = std::min(cap_, rows_[i] + a); return a; });
    }

    void update(float dt) {
        const std::size_t n = rows_.size();
        if (cap_ <= 0.0f || n < 2) return;
        // 滑落：先算出每一欄流向右邊的量，再一起套用，結果不受掃描方向影響，總量也不變
        const float k = std::min(0.25f, GROUND_SLIDE_RATE * dt);
        for (std::size_t x = 0; x < n; ++x) {
            const float diff = rows_[x] - rows_[(x + 1) % n];
            const float excess = std::fabs(diff) - GROUND_MAX_SLOPE;
            flow_[x] = excess > 0.0f ? std::copysign(excess * k, diff) : 0.0f;
        }
        const float keep = std::exp(-dt / meltSeconds_);
        for (std::size_t x = 0; x < n; ++x)
            rows_[x] = (rows_[x] - flow_[x] + flow_[(x + n - 1) % n]) * keep;
        for (std::size_t x = 0; x < n; ++x)
            if (std::fabs(rows_[x] - shown_[x]) > GROUND_SHOWN_STEP) shown_[x] = rows_[x];
    }

private:
    // 把 amount 攤到當欄（一半）與左右兩欄（各四分之一），表面才不會太碎。fn(欄, 份量)；回傳 fn 結果的總和
    template <typename Fn>
    float spread(int x, float amount, Fn fn) {
        const std::size_t n = rows_.size();
        if (n == 0) return 0.0f;
        const std::size_t c = static_cast<std::size_t>(x);
        return fn(c, 0.5f * amount) + fn((c + 1) % n, 0.25f * amount) + fn((c + n - 1) % n, 0.25f * amount);
    }

    float cap_ = 0.0f;
    float meltSeconds_ = 1.0f;
    std::vector<float> rows_, flow_, drift_, shown_;
};
