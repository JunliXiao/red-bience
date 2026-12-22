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
#include "scenes/rain_scene.cpp"
#include "scenes/snow_scene.cpp"
#undef private
template <typename S> static size_t aliveCount(S& s) { size_t n = 0; for (auto& v : s.layers_) for (auto& p : v) if (!p.dying) ++n; return n; }
template <typename S> static size_t totalCount(S& s) { size_t n = 0; for (auto& v : s.layers_) n += v.size(); return n; }
template <typename S> static size_t visibleCount(S& s, int w, int h) { std::vector<Cell> g(w * h); s.draw(g.data(), w, h, Rect{}); size_t n = 0; for (auto& c : g) if (c.glyph) ++n; return n; }
int main() {
    std::srand(11);
    Wind wind;
    Density dRain, dSnow, dSnow2, dRain2;   // 各場景用自己的密度，互不影響
    // ---- 1. 滿亮度的色位 = 原本的色碼（所以穩定時畫面與過渡機制加入前完全相同）----
    RainScene rain(wind, dRain); rain.resize(100, 30);
    for (int l = 0; l < 3; ++l) {
        assert(std::string(rain.pal_[RainScene::rainColor(l, 0, RAIN_FADE_STEPS - 1)]) == sgr256(RAIN_HEAD_COLOR[l], false));
        assert(std::string(rain.pal_[RainScene::rainColor(l, 1, RAIN_FADE_STEPS - 1)]) == sgr256(RAIN_TAIL_COLOR[l], false));
        for (int k = 0; k < RAIN_FADE_STEPS; ++k) assert(rain.pal_[RainScene::rainColor(l, 0, k)] && rain.pal_[RainScene::rainColor(l, 1, k)]);
    }
    printf("rain palette: %d layers x 2 parts x %d fade steps = %d slots used of %d\n", 3, RAIN_FADE_STEPS, 3 * 2 * RAIN_FADE_STEPS, PAL_SIZE - PAL_SCENE_0);
    SnowScene snow(wind, dSnow); snow.resize(100, 30);
    for (int l = 0; l < 3; ++l) assert(std::string(snow.pal_[SnowScene::flakeColor(l, SNOW_FADE_STEPS - 1)]) == sgr256(SNOW_COLOR[l], false));

    // ---- 2. Rain：普通 → 密集：數量漸進、新的雨滴由暗漸亮 ----
    size_t a0 = aliveCount(rain); dRain.handleKey('X');
    assert(aliveCount(rain) == a0 && totalCount(rain) == a0);          // 按下的當下什麼都沒變（沒有突然冒出來）
    size_t target = 0; for (int l = 0; l < 3; ++l) target += rain.targetCount(l);
    size_t prevAlive = a0, maxJump = 0; int firstFull = -1;
    for (int f = 1; f <= 120; ++f) {
        rain.update(1.0f / 15);
        size_t al = aliveCount(rain); maxJump = std::max(maxJump, al - prevAlive); prevAlive = al;
        if (firstFull < 0 && al == target) firstFull = f;
    }
    printf("rain: %zu -> %zu drops; max added in one frame = %zu; first reached target at frame %d (%.1f s)\n", a0, target, maxJump, firstFull, firstFull / 15.0);
    assert(aliveCount(rain) == target && totalCount(rain) == target && maxJump < (target - a0) / 4);
    for (auto& v : rain.layers_) for (auto& p : v) assert(p.fade == 1.0f && !p.dying);

    // ---- 3. Snow：增加到一半時改變主意，往下按兩次（密集 → 普通 → 稀疏）----
    size_t s0 = aliveCount(snow); dSnow.handleKey('X');
    for (int f = 0; f < 15; ++f) snow.update(1.0f / 15);                 // 增加到一半時又按
    size_t mid = aliveCount(snow); dSnow.handleKey('Z'); dSnow.handleKey('Z');
    size_t sTarget = 0; for (int l = 0; l < 3; ++l) sTarget += snow.targetCount(l);
    for (int f = 0; f < 300; ++f) snow.update(1.0f / 15);
    printf("snow: start %zu, after 1 s %zu, then retargeted to %zu -> settled alive=%zu total=%zu\n", s0, mid, sTarget, aliveCount(snow), totalCount(snow));
    assert(aliveCount(snow) == sTarget && totalCount(snow) == sTarget);
    for (auto& v : snow.layers_) for (auto& p : v) assert(p.fade == 1.0f && !p.dying);

    // ---- 4. 淡出的雪花一直往下落到底就直接結束，不會在頂端重生 ----
    SnowScene s2(wind, dSnow2); s2.resize(60, 20); dSnow2.handleKey('Z');   // 普通 → 稀疏
    for (int f = 0; f < 600; ++f) { s2.update(1.0f / 15); for (auto& v : s2.layers_) for (auto& p : v) assert(!(p.dying && p.y < -1.1f)); }
    assert(aliveCount(s2) == totalCount(s2));

    // ---- 5. 可見格數逐幀變化平滑（畫出來的格數，不只是粒子數）----
    RainScene r3(wind, dRain2); r3.resize(100, 30); dRain2.handleKey('X');
    size_t prevV = visibleCount(r3, 100, 30), maxV = 0, v0 = prevV;
    for (int f = 0; f < 90; ++f) { r3.update(1.0f / 15); size_t vv = visibleCount(r3, 100, 30); maxV = std::max(maxV, vv > prevV ? vv - prevV : prevV - vv); prevV = vv; }
    printf("rain visible cells: %zu -> %zu, max change between consecutive frames = %zu\n", v0, prevV, maxV);
    assert(prevV > v0 * 3 / 2 && maxV < (prevV - v0) / 3);

    // ---- 6. 視窗縮放：立即重新散佈（不經過過渡），狀態乾淨 ----
    dRain2.handleKey('Z'); r3.update(1.0f / 15); r3.resize(50, 12);
    assert(aliveCount(r3) == totalCount(r3)); for (auto& v : r3.layers_) for (auto& p : v) assert(p.fade == 1.0f && !p.dying);
    r3.resize(0, 0); r3.update(0.1f); dRain2.handleKey('X'); r3.update(0.1f);
    puts("rain/snow density transitions: all asserts passed");
}
