// 共用密度：外殼持有一份檔位，三個場景都讀它；切換場景時不重置。
#define private public
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>
#include "core/wind.cpp"
#include "scenes/matrix_scene.cpp"
#include "scenes/rain_scene.cpp"
#include "scenes/snow_scene.cpp"
#undef private

static bool near(float a, float b) { return std::fabs(a - b) < 1e-6f; }

template <class S> static size_t total(const S& s) {
    size_t n = 0;
    for (const auto& v : s.layers_) n += v.size();
    return n;
}

int main() {
    std::srand(9);

    // Density 本身：只認 Z / X，到頭停住；回傳值表示「這個鍵屬於密度」
    Density d;
    assert(d.level == DEFAULT_DENSITY_LEVEL && DEFAULT_DENSITY_LEVEL == 1);
    assert(!d.handleKey('C') && !d.handleKey(' ') && !d.handleKey('A') && !d.handleKey(K_LEFT) && d.level == 1);
    assert(d.handleKey('X') && d.level == 2);
    assert(d.handleKey('X') && d.level == 2);   // 已在最密：鍵仍屬於密度，檔位不變
    assert(d.handleKey('Z') && d.handleKey('Z') && d.level == 0);
    assert(d.handleKey('Z') && d.level == 0);   // 已在最疏
    d.level = DEFAULT_DENSITY_LEVEL;

    // 三個場景讀同一份：改一次，三邊的氣氛密度一起變，而且不需要對場景做任何事
    Wind wind;
    auto matrix = makeMatrixScene(d);
    auto rain = makeRainScene(wind, d);
    auto snow = makeSnowScene(wind, d);
    for (Scene* s : {matrix.get(), rain.get(), snow.get()}) s->resize(80, 24);
    d.handleKey('X');
    for (Scene* s : {matrix.get(), rain.get(), snow.get()}) assert(near(s->ambience().density, 1.0f));
    d.handleKey('Z'); d.handleKey('Z');
    for (Scene* s : {matrix.get(), rain.get(), snow.get()}) assert(near(s->ambience().density, 0.0f));

    // 切換場景不重置：共用檔位改了之後，場景重新配置（切換場景時外殼會呼叫 resize）就直接是那一檔，
    // 不是先回到預設的普通。每個場景都跟「自己在普通檔位的數量」比較。
    {
        Density dd;
        Wind w;
        RainScene r(w, dd); SnowScene s(w, dd);
        r.resize(100, 30); s.resize(100, 30);
        const size_t rainNormal = total(r), snowNormal = total(s);

        dd.level = 2;                        // 最密
        r.resize(100, 30); s.resize(100, 30);
        assert(total(r) > rainNormal && total(s) > snowNormal);
        assert(near(r.ambience().density, 1.0f) && near(s.ambience().density, 1.0f));

        dd.level = 0;                        // 最疏
        r.resize(100, 30); s.resize(100, 30);
        assert(total(r) < rainNormal && total(s) < snowNormal);
        assert(near(r.ambience().density, 0.0f) && near(s.ambience().density, 0.0f));

        // 已經運轉中的場景：只改共用檔位，數量會自己漸進地趕上（外殼不需要通知場景）
        dd.level = 2;
        for (int i = 0; i < 600; ++i) r.update(1.0f / 15);
        assert(total(r) > rainNormal);
    }

    // 各場景的「檔位 → 數量」對照表都和共用的檔位數一致（編譯時由 static_assert 保證；這裡再確認一次）
    static_assert(DENSITY_LEVELS == 3, "audio mapping and key hints assume three levels");

    // Matrix：密度變了，還在畫面上方排隊的雨滴在下一次 update() 重抽；沒變就不動（也不消耗隨機數）
    {
        Density dm;
        MatrixScene m(dm);
        m.resize(60, 20);
        std::vector<float> before;
        bool deep = false;
        for (const auto& dr : m.drops_) { before.push_back(dr.pos); if (dr.pos < -1.0f) deep = true; }
        assert(deep);                        // 前提：普通檔位下，有雨滴排在很上面

        std::srand(4); const int expected = std::rand();
        std::srand(4);
        m.update(0.0f);                      // 密度沒變、dt = 0：位置不動
        for (size_t i = 0; i < before.size(); ++i) assert(m.drops_[i].pos == before[i]);
        assert(std::rand() == expected);     // 也沒有消耗隨機數

        dm.level = 2;                        // 最密：排隊間隔是 0，排隊中的全部立刻擠到畫面邊緣
        m.update(0.0f);
        for (const auto& dr : m.drops_) assert(dr.pos > -1.0f);
        assert(m.appliedDensity_ == 2 && near(m.ambience().density, 1.0f));

        dm.level = 0;                        // 切走再切回來：resize 直接以目前的檔位重新配置
        m.resize(60, 20);
        assert(m.appliedDensity_ == 0 && near(m.ambience().density, 0.0f));
    }

    puts("shared density: all asserts passed");
    return 0;
}
