// 陣風吹雪：什麼時候吹得起來、往哪裡飄、總量不變。
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#define private public
#include "core/wind.cpp"
#include "scenes/snow_scene.cpp"
#undef private

static float total(const SnowGround& g, const SnowSpray& s) {
    float t = 0;
    for (float r : g.rows_) t += r;
    for (const auto& p : s.grains()) t += p.amount;
    return t;
}

int main() {
    const float dt = 1.0f / 15;
    // 1. 總量不變、往下風處飄、停風後全部落地（不呼叫 ground.update，排除融化）
    for (float vx : {-30.0f, 30.0f}) {
        std::srand(3);
        SnowGround g; g.resize(100, 30, 0.0f);
        for (int x = 40; x < 60; ++x) g.rows_[x] = 5.0f;
        SnowSpray s; const float before = total(g, s); std::size_t most = 0; float highest = 0;
        for (int i = 0; i < 15 * 4; ++i) {
            s.update(dt, vx, 1.3f, g, 100);
            most = std::max(most, s.grains().size());
            for (const auto& p : s.grains()) { assert(p.x >= 0.0f && p.x <= 100.0f && p.amount >= 0.0f); highest = std::max(highest, p.up); }
            for (float r : g.rows_) assert(r >= 0.0f && r <= g.maxRows());
        }
        assert(most > 0 && std::fabs(total(g, s) - before) < 0.01f);
        for (int i = 0; i < 15 * 5; ++i) s.update(dt, vx, 0.0f, g, 100);
        assert(s.grains().empty() && std::fabs(total(g, s) - before) < 0.01f);
        float left = 0, right = 0;                                      // 雪堆外側兩邊各多了多少
        for (int x = 10; x < 38; ++x) left += g.rows(x);
        for (int x = 62; x < 90; ++x) right += g.rows(x);
        printf("wind %+.0f: up to %zu grains, highest %.1f rows, moved left %.2f / right %.2f\n", vx, most, highest, left, right);
        assert(vx > 0 ? (right > 1.0f && left == 0.0f) : (left > 1.0f && right == 0.0f));
        assert(highest < 5.0f + SPRAY_RISE_MAX * SPRAY_RISE_MAX / (2.0f * SPRAY_GRAVITY) + 0.1f);
    }
    // 2. 沒有陣風、或積雪太薄：吹不起來；沒有陣風時也不消耗亂數
    {
        SnowGround g; g.resize(100, 30, 0.0f); SnowSpray s;
        for (float& r : g.rows_) r = 5.0f;
        std::srand(9); const int next = std::rand(); std::srand(9);
        for (int i = 0; i < 300; ++i) s.update(dt, 20.0f, 0.0f, g, 100);
        assert(s.grains().empty() && std::rand() == next);
        for (float& r : g.rows_) r = SPRAY_MIN_ROWS * 0.9f;
        for (int i = 0; i < 300; ++i) { s.update(dt, 20.0f, 1.6f, g, 100); assert(s.grains().empty()); }
    }
    // 3. 場景：無風時沒有細雪；有風時陣風來了才有；縮放視窗會清空；極端的視窗大小不出錯
    {
        std::srand(5); Wind w; w.seedGusts(1000); Density d; SnowScene s(w, d); s.resize(100, 30);
        for (int i = 0; i < 15 * 540; ++i) { w.step(dt); s.update(dt); assert(s.spray_.grains().empty()); }
        w.dir = 1; bool any = false; std::vector<Cell> grid(100 * 30);
        for (int i = 0; i < 15 * 60; ++i) {
            const bool calmBefore = w.gust == 0.0f && s.spray_.grains().empty();
            w.step(dt); s.update(dt);
            if (calmBefore && w.gust == 0.0f) assert(s.spray_.grains().empty());
            any = any || !s.spray_.grains().empty();
            s.draw(grid.data(), 100, 30, Rect{});
        }
        assert(any);
        for (int ww : {0, 1, 2, 3, 200}) for (int hh : {0, 1, 16, 60}) {
            s.resize(ww, hh); assert(s.spray_.grains().empty());
            std::vector<Cell> g2(static_cast<std::size_t>(ww) * hh + 1);
            for (float& r : s.ground_.rows_) r = s.ground_.maxRows();
            w.gust = 1.6f;
            for (int i = 0; i < 30; ++i) { s.update(dt); s.draw(g2.data(), ww, hh, Rect{}); }
        }
    }
    puts("SnowSpray: all asserts passed");
}
