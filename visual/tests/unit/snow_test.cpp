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
int main() {
    std::srand(7);
    Wind wind;
    Density density;
    SnowScene s(wind, density);
    s.resize(80, 24);
    // 1. 數量：80×24×0.03 = 57.6 → 各層 29 / 19 / 10 附近
    size_t n0 = s.layers_[0].size(), n1 = s.layers_[1].size(), n2 = s.layers_[2].size();
    printf("flakes per layer (far/mid/near): %zu / %zu / %zu  (total %zu)\n", n0, n1, n2, n0 + n1 + n2);
    assert(n0 + n1 + n2 >= 56 && n0 + n1 + n2 <= 60);

    // 2. 落速：無風，0.5 秒後每片的 y 增量 = 層速度 × 個體倍率 × 0.5（沒有重生的那些）
    std::vector<std::vector<float>> y0(3);
    for (int l = 0; l < 3; ++l) for (auto& f : s.layers_[l]) y0[l].push_back(f.y);
    for (int i = 0; i < 5; ++i) s.update(0.1f);
    for (int l = 0; l < 3; ++l) for (size_t i = 0; i < s.layers_[l].size(); ++i) {
        const auto& f = s.layers_[l][i];
        float dy = f.y - y0[l][i];
        if (dy < 0) continue;  // 重生過
        float expect = SNOW_FALL_SPEED[l] * f.speed * 0.5f;
        assert(std::fabs(dy - expect) < 1e-3f);
        assert(f.speed >= 1 - SNOW_SPEED_JITTER - 1e-4f && f.speed <= 1 + SNOW_SPEED_JITTER + 1e-4f);
    }
    puts("fall speed per layer: OK (y advances by FALL_SPEED[layer] * speed * dt, jitter within +-25%)");

    // 3. 無風時基準 x 不動；畫出的欄位只靠搖擺，偏離基準不超過該層幅度上限
    std::vector<float> x0, yb; for (auto& f : s.layers_[2]) { x0.push_back(f.x); yb.push_back(f.y); }
    for (int i = 0; i < 20; ++i) s.update(0.1f);
    int unmoved = 0;
    for (size_t i = 0; i < s.layers_[2].size(); ++i) {
        if (s.layers_[2][i].y < yb[i]) continue;          // 這片重生過（新的隨機 x），不比較
        assert(s.layers_[2][i].x == x0[i]); ++unmoved;     // 沒重生的：無風時基準 x 完全不動
    }
    printf("no wind: %d near flakes kept their base x exactly\n", unmoved);
    assert(unmoved > 0);
    for (int l = 0; l < 3; ++l) for (auto& f : s.layers_[l]) assert(f.amp <= SNOW_SWAY_AMPLITUDE[l] + 1e-4f && f.amp >= SNOW_SWAY_AMPLITUDE[l] * 0.5f - 1e-4f);
    // 搖擺確實存在：同一片雪在不同相位畫出的欄位會變
    SnowScene t(wind, density); t.resize(80, 24);
    SnowScene::Flake& f = t.layers_[2][0]; f.x = 40.0f; f.amp = 1.8f; f.y = 10.0f; f.speed = 0; f.omega = 1.5f; f.phase = 0;
    for (auto& v : t.layers_) for (size_t i = (&v == &t.layers_[2] ? 1 : 0); i < v.size(); ++i) v[i].y = -5; // 其他移出畫面
    std::vector<Cell> grid(80 * 24);
    int minC = 999, maxC = -1;
    for (int i = 0; i < 80; ++i) {
        std::fill(grid.begin(), grid.end(), Cell{});
        t.draw(grid.data(), 80, 24, Rect{});
        for (int x = 0; x < 80; ++x) if (grid[10 * 80 + x].glyph) { minC = std::min(minC, x); maxC = std::max(maxC, x); }
        f.phase += 0.1f;
    }
    printf("sway: one near flake drawn between columns %d and %d (base x=40, amp=1.8)\n", minC, maxC);
    assert(minC >= 38 && maxC <= 41 && maxC - minC >= 2);

    SnowScene u(wind, density); u.resize(200, 24); wind.cur = 0.0f;
    // 5. 重生：長時間後沒有任何雪花停留在畫面下方
    wind.cur = 0; for (int i = 0; i < 2000; ++i) u.update(0.1f);
    for (int l = 0; l < 3; ++l) for (auto& fl : u.layers_[l]) assert(fl.y < 24.0f && fl.y > -1.0001f && fl.x >= 0 && fl.x < 200);
    puts("respawn/bounds after 200 s: OK");

    // 6. 密度：X 升高、Z 減低，到頭停住（不循環）
    SnowScene v(wind, density); v.resize(80, 24);
    auto settled = [&](int key) {   // 按鍵、等過渡結束、回傳雪花數
        density.handleKey(key);
        for (int i = 0; i < 600; ++i) v.update(1.0f / 15);
        return v.layers_[0].size() + v.layers_[1].size() + v.layers_[2].size();
    };
    size_t base = v.layers_[0].size() + v.layers_[1].size() + v.layers_[2].size();
    size_t heavy = settled('X'), heavyAgain = settled('X');   // 已經最密：再按不變
    size_t back = settled('Z'), sparse = settled('Z'), sparseAgain = settled('Z');   // 已經最疏：再按不變
    printf("density (flakes): normal=%zu heavy=%zu/%zu normal=%zu sparse=%zu/%zu\n", base, heavy, heavyAgain, back, sparse, sparseAgain);
    assert(heavy > base && heavyAgain == heavy && back == base && sparse < base && sparseAgain == sparse);
    // 不認得的鍵與方向鍵：不要求整幀重畫
    assert(!v.onKey(' ') && !v.onKey('C') && !v.onKey('X') && !v.onKey(K_LEFT) && !v.onKey(K_UP));   // 密度鍵由外殼處理，場景不理會
    puts("SnowScene: all asserts passed");
}
