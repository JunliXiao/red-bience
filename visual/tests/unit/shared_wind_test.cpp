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
#include "scenes/matrix_scene.cpp"
#include "scenes/rain_scene.cpp"
#include "scenes/snow_scene.cpp"
#undef private
int main() {
    std::srand(3);
    Wind wind;
    Density density;
    RainScene rain(wind, density); SnowScene snow(wind, density); MatrixScene matrix(density);
    rain.resize(100, 30); snow.resize(100, 30);
    rain.onKey(K_RIGHT); assert(wind.dir == 1);                       // 在 Rain 設風
    matrix.onKey(K_LEFT); matrix.onKey(K_RIGHT); assert(wind.dir == 1); // Matrix 不理會方向鍵，風不變
    rain.onKey(K_UP); rain.onKey(K_DOWN); snow.onKey(K_UP); snow.onKey(K_DOWN); assert(wind.dir == 1 && wind.cur == 0.0f);  // 上下鍵已移除
    for (int i = 0; i < 60; ++i) wind.step(1.0f / 15);
    auto& f = snow.layers_[2][0]; f.y = 5; float x0 = f.x; snow.update(0.1f);
    float moved = f.x - x0; if (moved < -50) moved += 100;
    printf("wind set in Rain: snow near flake moved %+.2f cells in 0.1 s (wind.speedMps=%.3f)\n", moved, wind.speedMps());
    assert(moved > 1.5f);                                             // 切到 Snow：同一個 Wind，雪往右飄
    snow.onKey(K_LEFT); snow.onKey(K_LEFT); snow.onKey(K_LEFT); assert(wind.dir == -1);   // 到 -1 後不再動（不循環）
    assert(rain.currentSlant() > 0 || wind.cur > 0);                  // 緩動尚未走完：斜率仍朝原方向，不是瞬間翻轉
    for (int i = 0; i < 100; ++i) wind.step(1.0f / 15);
    assert(rain.currentSlant() < 0);                                   // 穩態後 Rain 也吹向左
    puts("shared Wind: OK");
}
