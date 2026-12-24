// 雨滴水花：在哪裡濺起、彈多高、往哪裡飄、同時有多少。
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
#include "core/info_panel.cpp"
#include "scenes/rain_scene.cpp"
#undef private

int main() {
    const float dt = 1.0f / 15;
    constexpr int W = 100, H = 30;
    // 1. 一顆水珠：彈得不高、很快消失；風往哪吹就偏向哪邊
    for (float vx : {-40.0f, 0.0f, 40.0f}) {
        std::srand(3); RainSplash s; float highest = 0, drift = 0; int longest = 0;
        for (int n = 0; n < 500; ++n) {
            s.hit(50.0f, 30, false, vx);
            assert(!s.droplets().empty() && s.droplets().size() <= 2);
            int frames = 0;
            while (!s.droplets().empty()) {
                for (const auto& d : s.droplets()) { highest = std::max(highest, d.up); drift += d.x - 50.0f; }
                s.update(dt); ++frames;
            }
            longest = std::max(longest, frames);
        }
        printf("wind %+.0f: highest %.2f rows, longest %d frames, drift %+.0f\n", vx, highest, longest, drift);
        assert(highest < 1.5f && longest <= 8);
        if (vx != 0.0f) assert(drift * vx > 0.0f);
    }
    // 2. 場景：看板開著時上緣才有水花，位置在看板範圍內；關閉後只剩地面。補畫不會蓋到看板本身
    for (int level = 0; level < 3; ++level) {
        std::srand(5); Wind w; Density d; d.level = level; RainScene s(w, d); s.resize(W, H);
        InfoPanel panel; std::vector<Cell> g(W * H); double onPanel = 0, onGround = 0; size_t most = 0;
        for (int i = 0; i < 3000; ++i) {
            if (i == 1500) panel.toggle();
            const Rect r = panel.refresh(W, H, SysInfo{});
            std::fill(g.begin(), g.end(), Cell{}); s.draw(g.data(), W, H, r); panel.draw(g.data(), W, H);
            const std::vector<Cell> before = g;
            s.drawOver(g.data(), W, H);
            for (int c = i < 1500 ? r.y0 + 1 : 0; c < H; ++c) for (int x = 0; x < W; ++x) if (i < 1500 || i > 1510) assert(g[c * W + x] == before[c * W + x]);
            for (const Cell& c : g) assert(c.glyph == 0 || s.palette()[c.color] != nullptr);
            s.update(dt);
            size_t p = 0;
            for (const auto& q : s.splash_.droplets()) {
                if (q.onPanel) { ++p; assert(q.base == 11 && q.x > 34.0f && q.x < 66.0f); } else assert(q.base == H);
            }
            if (i < 1500) { onPanel += p; onGround += s.splash_.droplets().size() - p; } else if (i > 1510) assert(p == 0);
            most = std::max(most, s.splash_.droplets().size());
        }
        printf("level %d: on average %.1f droplets on the panel, %.1f on the ground, at most %zu\n", level, onPanel / 1500, onGround / 1500, most);
        assert(onPanel > 0 && onGround > onPanel);
    }
    // 3. 縮放視窗會清空；極端的視窗大小、有風、開關看板都不出錯
    {
        std::srand(6); Wind w; w.seedGusts(9); w.dir = -1; Density d; d.level = 2; RainScene s(w, d); InfoPanel panel;
        for (int ww : {0, 1, 5, 27, 120}) for (int hh : {0, 1, 5, 8, 40}) {
            s.resize(ww, hh); assert(s.splash_.droplets().empty());
            std::vector<Cell> g(static_cast<size_t>(ww) * hh + 1);
            for (int i = 0; i < 400; ++i) {
                if (i % 100 == 99) panel.toggle();
                s.draw(g.data(), ww, hh, panel.refresh(ww, hh, SysInfo{})); s.drawOver(g.data(), ww, hh); w.step(dt); s.update(dt);
            }
        }
    }
    puts("RainSplash: all asserts passed");
}
