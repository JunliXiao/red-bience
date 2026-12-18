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
    // 風速是固定的一個值：收斂後 = ±WIND_SPEED_MPS
    w.dir = 1; for (int i = 0; i < 300; ++i) w.step(1.0f / 15);
    printf("right: speed = %+.4f m/s (WIND_SPEED_MPS = %.2f)\n", w.speedMps(), WIND_SPEED_MPS);
    assert(std::fabs(w.speedMps() - WIND_SPEED_MPS) < 1e-3f);
    w.dir = -1; for (int i = 0; i < 300; ++i) w.step(1.0f / 15);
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
    puts("Wind: all asserts passed");
}
