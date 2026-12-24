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
#undef private
int main() {
    Wind w;
    assert(w.dir == 0 && w.cur == 0.0f && w.speedMps() == 0.0f);                 // 預設無風
    for (int i = 0; i < 5; ++i) w.handleKey(K_RIGHT);  assert(w.dir == 1);        // 不循環：夾在 +1
    for (int i = 0; i < 5; ++i) w.handleKey(K_LEFT);   assert(w.dir == -1);       // 夾在 -1
    w.handleKey(K_RIGHT); assert(w.dir == 0);                                      // 從 -1 回到 0，沒有跳過無風
    // 上下鍵已經移除：不屬於風，也不改變任何狀態
    Wind before = w;
    assert(!w.handleKey(K_UP) && !w.handleKey(K_DOWN) && !w.handleKey('X'));
    assert(w.dir == before.dir && w.cur == before.cur);
    // 沒有陣風時，風速是固定的一個值：收斂後 = ±WIND_SPEED_MPS（7 秒內不會有陣風）
    w = Wind{}; w.dir = 1; for (int i = 0; i < 105; ++i) w.step(1.0f / 15);
    printf("right: speed = %+.4f m/s (WIND_SPEED_MPS = %.2f)\n", w.speedMps(), WIND_SPEED_MPS);
    assert(std::fabs(w.speedMps() - WIND_SPEED_MPS) < 1e-3f);
    w = Wind{}; w.dir = -1; for (int i = 0; i < 105; ++i) w.step(1.0f / 15);
    assert(std::fabs(w.speedMps() + WIND_SPEED_MPS) < 1e-3f);
    // 右 → 左 的轉向會平滑經過 0
    w.dir = 1; w.cur = 1.0f; w.dir = -1; bool crossed = false; float prev = w.cur;
    for (int i = 0; i < 100; ++i) { w.step(1.0f / 15); if (prev > 0 && w.cur <= 0) crossed = true; assert(std::fabs(w.cur - prev) < 0.5f); prev = w.cur; }
    assert(crossed);
    // 緩動與幀率無關
    Wind a, b; a.dir = b.dir = 1;
    for (int i = 0; i < 15; ++i) a.step(1.0f / 15);
    for (int i = 0; i < 60; ++i) b.step(1.0f / 60);
    printf("easing after 1 s: 15fps=%.5f 60fps=%.5f (expect %.5f)\n", a.cur, b.cur, 1.0f - std::exp(-1.0f / WIND_EASE_SECONDS));
    assert(std::fabs(a.cur - b.cur) < 1e-4f);

    // ---- 陣風 ----
    static_assert(GUST_INTERVAL_MIN_SECONDS > 7.0f, "steady-wind checks above assume no gust in the first 7 s");
    // 無風永遠不起陣風
    { Wind c; for (int i = 0; i < 15 * 600; ++i) { c.step(1.0f / 15); assert(c.gust == 0.0f && c.speedMps() == 0.0f); } }
    // 有風一小時：間隔、長度、峰值都在範圍內，方向不變、只加強、不跳變
    for (int dir : {-1, 1}) {
        Wind g; g.seedGusts(1000); g.dir = dir;
        const float dt = 1.0f / 15;
        int count = 0; float quiet = 0, blow = 0, peak = 0, last = 0, lo = 9, hi = 0;
        for (int i = 0; i < 15 * 3600; ++i) {
            g.step(dt);
            assert(g.gust >= 0.0f && g.gust <= GUST_PEAK_MAX + 1e-5f);
            assert(g.speedMps() * dir > 0.0f && std::fabs(g.speedMps()) >= std::fabs(g.cur) * WIND_SPEED_MPS - 1e-6f);
            assert(std::fabs(g.gust - last) < 0.1f);
            if (g.gust > 0.0f) {
                if (last == 0.0f) { assert(quiet > GUST_INTERVAL_MIN_SECONDS - 0.2f && quiet < GUST_INTERVAL_MAX_SECONDS + 0.2f); blow = peak = 0; ++count; }
                blow += dt; peak = std::max(peak, g.gust); quiet = 0;
            } else {
                if (last > 0.0f) {
                    assert(blow > GUST_RISE_SECONDS + GUST_FALL_MIN_SECONDS - 0.2f && blow < GUST_RISE_SECONDS + GUST_FALL_MAX_SECONDS + 0.2f);
                    assert(peak > GUST_PEAK_MIN * 0.95f); lo = std::min(lo, peak); hi = std::max(hi, peak);
                }
                quiet += dt;
            }
            last = g.gust;
        }
        printf("dir %+d: %d gusts in 1 h, peaks +%.2f .. +%.2f\n", dir, count, lo, hi);
        assert(count > 140 && count < 300 && hi - lo > 0.1f);
    }
    // 吹到一半關掉風：不跳變、平滑退到 0，之後不再起新的陣風
    { Wind g; g.dir = 1; while (g.gust < 0.3f) g.step(1.0f / 15);
      g.dir = 0; float p = g.speedMps();
      for (int i = 0; i < 15 * 60; ++i) { g.step(1.0f / 15); assert(std::fabs(g.speedMps() - p) < 0.3f); p = g.speedMps(); if (i > 15 * 10) assert(g.gust == 0.0f); }
      assert(std::fabs(p) < 1e-3f); }
    // 陣風的時間點與形狀和幀率無關
    { Wind g15, g60; g15.dir = g60.dir = 1; g15.seedGusts(7); g60.seedGusts(7); float worst = 0;
      for (int i = 0; i < 15 * 60; ++i) { g15.step(1.0f / 15); for (int k = 0; k < 4; ++k) g60.step(1.0f / 60); worst = std::max(worst, std::fabs(g15.gust - g60.gust)); }
      printf("15 vs 60 fps over 60 s: worst gust difference %.4f\n", worst); assert(worst < 0.1f); }
    // 陣風不可動用 std::rand()，否則會改變粒子的亂數序列
    { std::srand(9); const int r1 = std::rand(); std::srand(9); Wind g; g.dir = 1; for (int i = 0; i < 1500; ++i) g.step(1.0f / 15); assert(std::rand() == r1); }
    puts("Wind: all asserts passed");
}
