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
int main() {
    std::srand(5);
    Wind wind;
    Density density;
    RainScene rain(wind, density); rain.resize(100, 40);
    SnowScene snow(wind, density); snow.resize(100, 40);
    const float nearRain = RAIN_FALL_SPEED[2], nearSnow = SNOW_FALL_SPEED[2];
    printf("natural fall speed: rain %.2f m/s, snow %.2f m/s  (rows/s %.0f / %.0f, ROWS_PER_METER %.4f)\n", nearRain / ROWS_PER_METER, nearSnow / ROWS_PER_METER, nearRain, nearSnow, ROWS_PER_METER);

    // 1. 無風：斜率 0、橫向不動
    assert(rain.currentSlant() == 0.0f);

    // 2. 側風 +1（吹向右，穩態）：斜率 = 風速(列/秒) / 近層落速 * CELL_ASPECT
    wind.dir = 1; wind.cur = 1.0f;
    float slope = rain.currentSlant();
    float expect = WIND_SPEED_MPS * ROWS_PER_METER / nearRain * CELL_ASPECT;
    printf("rain slope (cells per row) at %.1f m/s crosswind: %.4f (expect %.4f); visual angle from vertical = %.1f deg\n", WIND_SPEED_MPS, slope, expect, std::atan(slope / CELL_ASPECT) * 57.2958f);
    assert(std::fabs(slope - expect) < 1e-5f && slope > 0);
    wind.cur = -1.0f; assert(std::fabs(rain.currentSlant() + expect) < 1e-5f);          // 吹向左：反號
    wind.cur = 2.0f;  assert(std::fabs(rain.currentSlant() - 2 * expect) < 1e-5f);      // 風速加倍，斜率加倍（線性）
    wind.cur = 1.0f;
    // 陣風最強時，雨絲仍然相連（斜率不超過 1），而且看得出比平常更斜
    wind.gust = GUST_PEAK_MAX; const float gustSlope = rain.currentSlant(); wind.gust = 0.0f;
    printf("rain slope at peak gust: %.2f\n", gustSlope);
    assert(gustSlope <= 1.0f && gustSlope > slope * 1.5f);
    // 每幀位移不超過雨絲長度，否則軌跡會變成虛線（15 FPS）
    for (int l = 0; l < 3; ++l) assert(RAIN_FALL_SPEED[l] * (1.0f + RAIN_SPEED_JITTER) / 15.0f <= RAIN_STREAK_LEN[l]);

    // 3. 垂直速度不受風影響；橫移 = 斜率 × 垂直位移；各層斜率一致（雨絲互相平行）
    for (int l = 0; l < 3; ++l) {
        auto& d = rain.layers_[l][0]; d.x = 50; d.y = 10; d.speed = 1.0f;
        float y0 = d.y, x0 = d.x;
        rain.update(0.05f);
        float dy = d.y - y0, dx = d.x - x0;
        printf("rain layer %d: dy=%.4f (= %.0f rows/s * 0.05)  dx/dy = %.4f\n", l, dy, RAIN_FALL_SPEED[l], dx / dy);
        assert(std::fabs(dy - RAIN_FALL_SPEED[l] * 0.05f) < 1e-4f);
        assert(std::fabs(dx / dy - slope) < 1e-4f);
    }
    // 風關掉後，同樣的 dt 垂直位移完全相同
    wind.cur = 0.0f;
    { auto& d = rain.layers_[1][0]; d.x = 50; d.y = 10; d.speed = 1.0f; rain.update(0.05f); assert(std::fabs((d.y - 10.0f) - RAIN_FALL_SPEED[1] * 0.05f) < 1e-4f); assert(d.x == 50.0f); }

    // 4. 雪：近層橫向速度 = 風速(列/秒) * CELL_ASPECT；各層依落速比例縮小；垂直速度不受風影響
    wind.cur = 1.0f;
    float nearVx = WIND_SPEED_MPS * ROWS_PER_METER * CELL_ASPECT;
    for (int l = 0; l < 3; ++l) {
        auto& f = snow.layers_[l][0]; f.x = 50; f.y = 10; f.speed = 1.0f;
        float y0 = f.y, x0 = f.x;
        snow.update(0.1f);
        float dy = f.y - y0, vx = (f.x - x0) / 0.1f;
        float expectVx = nearVx * SNOW_FALL_SPEED[l] / nearSnow;
        printf("snow layer %d: vx = %.2f cells/s (expect %.2f), vy = %.2f rows/s, slope = %.2f cells/row\n", l, vx, expectVx, dy / 0.1f, vx / (dy / 0.1f));
        assert(std::fabs(vx - expectVx) < 1e-3f);
        assert(std::fabs(dy - SNOW_FALL_SPEED[l] * 0.1f) < 1e-4f);     // 垂直速度和無風時一樣
    }
    // 5. 同一陣風：雪比雨飄得斜（斜率比 = 雨的自然落速 / 雪的自然落速）
    float snowSlope = nearVx / nearSnow;
    printf("same wind: rain slope %.2f, snow slope %.2f  (ratio %.2f = fall-speed ratio %.2f)\n", slope, snowSlope, snowSlope / slope, nearRain / nearSnow);
    assert(std::fabs(snowSlope / slope - nearRain / nearSnow) < 1e-3f);
    puts("rain/snow wind physics: all asserts passed");
}
