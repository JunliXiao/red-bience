// 看板上緣積雪：雪積在看板的上框線上，中間高、兩端薄；看板關閉時碎成幾塊掉下，併入地面積雪（模型見 docs/DESIGN.md §6）。
// 只有邏輯，不管字元與顏色；由 Snow 場景使用。
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <vector>

#include "core/types.h"
#include "core/util.h"
#include "scenes/snow_ground.h"

// ---- 可調參數 ----（積雪的快慢和地面相同，見 GROUND_ROWS_PER_MINUTE）
constexpr float PANEL_SNOW_MAX_ROWS  = 2.0f;    // 高度上限（列）；越接近上限積得越慢
constexpr float PANEL_SNOW_UNEVEN    = 0.45f;   // 各處上限的高低差（佔上限的比例，0 = 積滿後頂端全平）
constexpr float PANEL_SNOW_MAX_SLOPE = 0.35f;   // 相鄰兩欄的高度差超過這個值（列）就滑落；看板外側視為 0，所以兩端較薄
constexpr float PANEL_FALL_GRAVITY   = 30.0f;   // 掉落的加速度（列／秒²）
constexpr float PANEL_FALL_JITTER    = 0.15f;   // 每欄加速度的隨機差異（±15%），掉落途中才會逐漸散開
constexpr float PANEL_FALL_DELAY     = 0.35f;   // 各塊開始掉落的先後，最多差幾秒
constexpr int   PANEL_CHUNK_MIN      = 3;       // 一塊的寬度（欄）
constexpr int   PANEL_CHUNK_MAX      = 7;

class PanelSnow {
public:
    // 正在掉落的一欄雪。bottom 是底部的位置（由畫面頂端算起的列數，往下為正）
    struct Piece {
        int   x = 0;
        float bottom = 0.0f, speed = 0.0f, gravity = 0.0f;
        float delay = 0.0f;                 // 還要等幾秒才開始掉
        float amount = 0.0f, shown = 0.0f;  // 實際的量、畫面上的高度（列）
    };

    // phase（0 ~ 1）決定頂端起伏的位置
    void clear(float phase) {
        rows_.clear(); shown_.clear(); flow_.clear(); cap_.clear(); pieces_.clear();
        phase_ = phase;
    }

    // 每幀告知看板的保留區（含四周各 1 格留白；關閉時為空矩形）。看板剛關閉時，積雪開始掉落
    void setPanel(const Rect& reserved) {
        const int width = std::max(0, reserved.x1 - reserved.x0 - 2);
        if (width == static_cast<int>(rows_.size())) {
            if (width > 0) { left_ = reserved.x0 + 1; base_ = reserved.y0 + 1; }
            return;
        }
        if (width == 0) release();
        left_ = reserved.x0 + 1;
        base_ = reserved.y0 + 1;
        rows_.assign(static_cast<std::size_t>(width), 0.0f);
        shown_ = flow_ = cap_ = rows_;
        // 兩個不同波長的起伏相加；每次打開看板都換一個位置
        constexpr float TWO_PI = 6.28318531f;
        phase_ = std::fmod(phase_ + 0.618f, 1.0f);
        for (std::size_t i = 0; i < cap_.size(); ++i) {
            const float t = TWO_PI * static_cast<float>(i) / static_cast<float>(width);
            const float wave = 0.6f * std::sin(1.6f * t + TWO_PI * phase_) + 0.4f * std::sin(3.7f * t + TWO_PI * 2.7f * phase_);
            cap_[i] = PANEL_SNOW_MAX_ROWS * (1.0f - PANEL_SNOW_UNEVEN * (0.5f - 0.5f * wave));
        }
    }

    int left() const { return left_; }                           // 最左邊一欄
    int right() const { return left_ + static_cast<int>(rows_.size()); }   // 最右邊一欄的下一欄
    int base() const { return base_; }                           // 上框線所在的列；雪積在它上面
    bool covers(int x) const { return x >= left_ && x < right(); }
    float rows(int x) const { return rows_[static_cast<std::size_t>(x - left_)]; }
    float shownRows(int x) const { return shown_[static_cast<std::size_t>(x - left_)]; }
    const std::vector<Piece>& pieces() const { return pieces_; }

    // 一片雪由 y0 落到 y1、位在第 x 欄：經過看板上緣就加高。雪花本身照舊從看板後面飄過，下方才不會少一塊雪
    void pass(int x, float y0, float y1, float amount) {
        const float edge = static_cast<float>(base_);
        if (!covers(x) || y0 >= edge || y1 < edge) return;
        add(x, 0.5f * amount);
        add(x - 1, 0.25f * amount);
        add(x + 1, 0.25f * amount);
    }

    // 從第 x 欄拿走 / 放回一些積雪（陣風吹雪用）。take 回傳實際拿走的量
    float take(int x, float amount) {
        float& r = rows_[static_cast<std::size_t>(x - left_)];
        const float t = std::min(r, amount);
        r -= t;
        return t;
    }
    void put(int x, float amount) {
        float& r = rows_[static_cast<std::size_t>(x - left_)];
        r = std::min(PANEL_SNOW_MAX_ROWS, r + amount);
    }

    void update(float dt, SnowGround& ground, int w, int h) {
        slide(dt);
        for (std::size_t i = 0; i < pieces_.size();) {
            Piece& p = pieces_[i];
            if (p.delay > 0.0f) { p.delay -= dt; ++i; continue; }
            p.speed += p.gravity * dt;
            p.bottom += p.speed * dt;
            const bool inside = p.x >= 0 && p.x < w;             // 視窗比看板窄時，畫面外的直接消失
            if (inside && p.bottom < static_cast<float>(h) - ground.rows(p.x)) { ++i; continue; }
            if (inside) ground.put(p.x, p.amount);
            p = pieces_.back();
            pieces_.pop_back();
        }
    }

private:
    void add(int x, float amount) {
        if (!covers(x)) return;                                  // 落在邊緣外的就不算
        const std::size_t i = static_cast<std::size_t>(x - left_);
        const float full = std::min(1.0f, rows_[i] / cap_[i]);
        rows_[i] = std::min(PANEL_SNOW_MAX_ROWS, rows_[i] + amount * (1.0f - full * full * full * full));
    }

    // 太陡就往低處滑（作法同 SnowGround）；左右不相連，滑出邊緣的就消失
    void slide(float dt) {
        const std::size_t n = rows_.size();
        if (n == 0) return;
        const float k = std::min(0.25f, GROUND_SLIDE_RATE * dt);
        const auto flow = [k](float diff) {
            const float excess = std::fabs(diff) - PANEL_SNOW_MAX_SLOPE;
            return excess > 0.0f ? std::copysign(excess * k, diff) : 0.0f;
        };
        const float offLeft = flow(rows_[0]);
        for (std::size_t i = 0; i < n; ++i) flow_[i] = flow(rows_[i] - (i + 1 < n ? rows_[i + 1] : 0.0f));
        for (std::size_t i = 0; i < n; ++i) {
            rows_[i] += (i > 0 ? flow_[i - 1] : -offLeft) - flow_[i];
            if (std::fabs(rows_[i] - shown_[i]) > GROUND_SHOWN_STEP) shown_[i] = rows_[i];
        }
    }

    // 失去支撐：切成幾塊，各自晚一點點開始掉
    void release() {
        int chunk = 0;
        float delay = 0.0f;
        for (std::size_t i = 0; i < rows_.size(); ++i) {
            if (chunk-- == 0) {
                chunk = PANEL_CHUNK_MIN + std::rand() % (PANEL_CHUNK_MAX - PANEL_CHUNK_MIN + 1) - 1;
                delay = PANEL_FALL_DELAY * frand();
            }
            if (rows_[i] <= 0.0f) continue;
            Piece p;
            p.x = left_ + static_cast<int>(i);
            p.bottom = static_cast<float>(base_);
            p.gravity = PANEL_FALL_GRAVITY * (1.0f + (frand() * 2.0f - 1.0f) * PANEL_FALL_JITTER);
            p.delay = delay;
            p.amount = rows_[i];
            p.shown = shown_[i];
            pieces_.push_back(p);
        }
    }

    int left_ = 0, base_ = 0;
    float phase_ = 0.0f;
    std::vector<float> rows_, shown_, flow_, cap_;   // cap_ = 各欄自己的高度上限
    std::vector<Piece> pieces_;
};
