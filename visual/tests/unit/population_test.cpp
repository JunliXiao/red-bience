#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include "core/types.h"
#include "core/util.h"
#include "core/population.h"
struct P { float fade = 1.0f; bool dying = false; int id = 0; };
static std::size_t alive(const std::vector<P>& v) { std::size_t n = 0; for (auto& p : v) if (!p.dying) ++n; return n; }
int main() {
    std::srand(9);
    // ---- 淡化顏色 ----
    assert(fadeXterm256(39, 1.0f) == 39 && fadeXterm256(231, 1.0f) == 231);
    for (int c : {24, 31, 32, 39, 117, 231, 245, 250}) {
        int prevLum = 1 << 30; int lastIdx = -1;
        for (int k = 5; k >= 1; --k) {
            int idx = fadeXterm256(c, k / 5.0f); Rgb r = xterm256ToRgb(idx);
            int lum = r.r + r.g + r.b; assert(idx >= 16 && idx <= 255);
            assert(lum <= prevLum);                                        // 越淡越暗（單調不增）
            prevLum = lum; lastIdx = idx;
        }
        (void)lastIdx;
    }
    printf("fade ladders (factor 1.0 -> 0.2):\n");
    for (int c : {117, 39, 31, 250, 231}) { printf("  base %3d:", c); for (int k = 5; k >= 1; --k) printf(" %3d", fadeXterm256(c, k / 5.0f)); puts(""); }
    assert(fadeLevel(0.0f, 5) == -1 && fadeLevel(0.001f, 5) == 0 && fadeLevel(1.0f, 5) == 4 && fadeLevel(0.5f, 5) == 2);

    // ---- 數量過渡：增加 ----
    std::vector<P> v(40); PopulationState st; int next = 1000;
    auto spawn = [&](P& p) { p.id = next++; };
    std::size_t maxStep = 0, prev = v.size();
    float t = 0; int frames = 0;
    while (alive(v) != 200 && frames < 600) { stepPopulation(v, 200, 1.0f / 15, 1.5f, 0.6f, st, spawn); ++frames; t += 1.0f / 15; maxStep = std::max(maxStep, v.size() - prev); prev = v.size(); }
    printf("increase 40 -> 200: reached in %.2f s (transition 1.5 s), max added per frame = %zu\n", t, maxStep);
    assert(alive(v) == 200 && maxStep <= 30 && t < 3.5f);                  // 逐幀最多加 30 隻（相對於差距 160），不是一次到位
    for (int i = 0; i < 60; ++i) stepPopulation(v, 200, 1.0f / 15, 1.5f, 0.6f, st, spawn);
    for (auto& p : v) assert(p.fade == 1.0f && !p.dying);                  // 全部完全可見、沒有殘留
    // 新生成的粒子一開始是完全透明
    std::vector<P> w(10); PopulationState st2; stepPopulation(w, 100, 1.0f / 15, 0.5f, 0.6f, st2, spawn);
    for (std::size_t i = 10; i < w.size(); ++i) assert(w[i].fade == 0.0f && !w[i].dying);

    // ---- 數量過渡：減少（淡出後才真正移除）----
    std::vector<P> d(200); PopulationState st3; std::size_t before = d.size(); t = 0; frames = 0; std::size_t maxDrop = 0, prevSize = d.size();
    while ((alive(d) != 50 || d.size() != 50) && frames < 600) { stepPopulation(d, 50, 1.0f / 15, 1.5f, 0.6f, st3, spawn); ++frames; t += 1.0f / 15; maxDrop = std::max(maxDrop, prevSize - d.size()); prevSize = d.size(); }
    printf("decrease 200 -> 50: fully settled in %.2f s, max removed per frame = %zu (淡出到 0 才移除)\n", t, maxDrop);
    assert(d.size() == 50 && alive(d) == 50 && before == 200);
    for (auto& p : d) assert(!p.dying && p.fade == 1.0f);

    // ---- 連按：增加途中改成減少、再改回增加；還在淡出的會被復活，不會殘留 ----
    std::vector<P> m(100); PopulationState st4;
    for (int i = 0; i < 60; ++i) { std::size_t target = (i < 15) ? 20 : (i < 30) ? 180 : (i < 45) ? 60 : 120; stepPopulation(m, target, 1.0f / 15, 1.5f, 0.6f, st4, spawn); }
    for (int i = 0; i < 200; ++i) stepPopulation(m, 120, 1.0f / 15, 1.5f, 0.6f, st4, spawn);
    printf("rapid target changes: settled at %zu alive / %zu total\n", alive(m), m.size());
    assert(alive(m) == 120 && m.size() == 120);
    for (auto& p : m) assert(!p.dying && p.fade == 1.0f);

    // ---- 穩定時不做事、不消耗隨機數 ----
    std::vector<P> s(50); PopulationState st5; std::srand(77); stepPopulation(s, 50, 1.0f / 15, 1.5f, 0.6f, st5, spawn); int r1 = std::rand(); std::srand(77); int r2 = std::rand();
    assert(r1 == r2 && s.size() == 50);
    // ---- 邊界：目標 0、空向量、transition 0 ----
    std::vector<P> e; PopulationState st6; stepPopulation(e, 0, 0.1f, 1.5f, 0.6f, st6, spawn); assert(e.empty());
    std::vector<P> z(5); for (int i = 0; i < 30; ++i) stepPopulation(z, 0, 1.0f / 15, 1.0f, 0.3f, st6, spawn); assert(z.empty());
    std::vector<P> q(3); stepPopulation(q, 10, 0.1f, 0.0f, 0.0f, st6, spawn); assert(q.size() == 10);   // transition 0：一次到位
    puts("population / fade: all asserts passed");
}
