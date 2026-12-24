// 地面積雪：堆積、滑落、融化、上限，以及 Snow 場景怎麼使用它。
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

static float total(const SnowGround& g) { float s = 0; for (float r : g.rows_) s += r; return s; }

int main() {
    // 1. 滑落：總量守恆（扣掉融化）、左右對稱、跨過左右邊界，最後坡度不超過上限
    {
        SnowGround g; g.resize(40, 40, 0.0f);
        g.rows_[0] = 6.0f;
        for (int i = 0; i < 15 * 60; ++i) g.update(1.0f / 15);
        const float expect = 6.0f * std::exp(-60.0f / g.meltSeconds_);
        printf("slide: total %.3f (expect %.3f), peak %.2f\n", total(g), expect, g.rows(0));
        assert(std::fabs(total(g) - expect) < 0.01f);
        for (int x = 0; x < 40; ++x) {
            assert(g.rows(x) >= 0.0f && std::fabs(g.rows(x) - g.rows((40 - x) % 40)) < 1e-3f);
            assert(std::fabs(g.rows(x) - g.rows((x + 1) % 40)) < GROUND_MAX_SLOPE + 0.02f);
        }
    }
    // 2. 一直往同一欄落雪，也不會超過上限
    {
        SnowGround g; g.resize(40, 40, 0.3f);
        for (int i = 0; i < 20000; ++i) { g.land(5, 0.2f); for (float r : g.rows_) assert(r >= 0.0f && r <= g.maxRows()); }
    }
    // 3. 視窗太矮不積雪；極小的視窗也不出錯；重新配置會清空
    {
        SnowGround g; g.resize(40, GROUND_MIN_WINDOW_ROWS - 1, 0.5f);
        for (int x = 0; x < 40; ++x) g.land(x, 0.2f);
        g.update(0.1f); assert(total(g) == 0.0f);
        for (int w = 0; w <= 3; ++w) { g.resize(w, 30, 0.5f); for (int x = 0; x < w; ++x) g.land(x, 0.2f); g.update(0.1f); }
        g.resize(10, 30, 0.5f); g.land(1, 0.2f); assert(total(g) > 0.0f);
        g.resize(10, 30, 0.5f); assert(total(g) == 0.0f);
    }
    // 4. 場景：雪越密積得越高，長時間後穩定且低於上限；雪花停在雪面上，不會埋進去
    float mean[3] = {};
    for (int level = 0; level < 3; ++level) {
        std::srand(11); Wind wind; Density d; d.level = level;
        SnowScene s(wind, d); s.resize(100, 30);
        assert(total(s.ground_) == 0.0f);
        for (int i = 0; i < 15 * 2400; ++i) {
            s.update(1.0f / 15);
            if (i == 15 * 60) {                 // 第一分鐘積的量大致等於設定值（和雪花數量無關）
                const float got = total(s.ground_) / 100.0f;
                printf("level %d after 1 min: %.2f rows (set to %.2f)\n", level, got, GROUND_ROWS_PER_MINUTE[level]);
                assert(std::fabs(got - GROUND_ROWS_PER_MINUTE[level]) < 0.25f * GROUND_ROWS_PER_MINUTE[level]);
            }
            for (int x = 0; x < 100; ++x) assert(std::fabs(s.ground_.rows(x) - s.ground_.shownRows(x)) <= GROUND_SHOWN_STEP + 1e-5f);
            for (float r : s.ground_.rows_) assert(r >= 0.0f && r <= s.ground_.maxRows());
        }
        mean[level] = total(s.ground_) / 100.0f;
        std::vector<Cell> grid(100 * 30);
        s.draw(grid.data(), 100, 30, Rect{});
        for (int x = 0; x < 100; ++x) for (int r = 0; r < static_cast<int>(s.ground_.shownRows(x)); ++r)
            assert(grid[(29 - r) * 100 + x].glyph == SNOW_GROUND_BODY_GLYPH);
        for (const Cell& c : grid) assert(c.glyph == 0 || s.palette()[c.color] != nullptr);
    }
    printf("mean height after 40 min: %.2f / %.2f / %.2f rows (sparse / normal / heavy)\n", mean[0], mean[1], mean[2]);
    assert(mean[0] > 1.0f && mean[0] < mean[1] && mean[1] < mean[2] && mean[2] < 30 * GROUND_MAX_FRACTION);
    // 5. 切換密度的過渡不會讓積雪突然增加
    {
        std::srand(12); Wind wind; Density d; SnowScene s(wind, d); s.resize(100, 30);
        for (int i = 0; i < 15 * 300; ++i) s.update(1.0f / 15);
        d.handleKey('X'); float last = total(s.ground_), worst = 0;
        for (int i = 0; i < 15 * 5; ++i) { s.update(1.0f / 15); worst = std::max(worst, total(s.ground_) - last); last = total(s.ground_); }
        printf("density change: biggest one-frame gain %.2f\n", worst);
        assert(worst < 1.0f);
    }
    puts("SnowGround: all asserts passed");
}
