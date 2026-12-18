// 場景的氣氛狀態（ambience）、檔位換算與 AudioParams。
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>
#include "core/audio_params.h"
#include "core/wind.cpp"
#include "scenes/matrix_scene.cpp"
#include "scenes/rain_scene.cpp"
#include "scenes/snow_scene.cpp"

static bool near(float a, float b) { return std::fabs(a - b) < 1e-6f; }

int main() {
    std::srand(1);

    // 檔位換算
    assert(near(levelFraction(0, 3), 0.0f) && near(levelFraction(1, 3), 0.5f) && near(levelFraction(2, 3), 1.0f));
    assert(near(levelFraction(0, 1), 0.5f));   // 沒有可調維度 → 中間值

    Wind wind;
    auto matrix = makeMatrixScene();
    auto rain = makeRainScene(wind);
    auto snow = makeSnowScene(wind);
    for (Scene* s : {matrix.get(), rain.get(), snow.get()}) s->resize(80, 24);

    // 預設檔位（密度 / 速度都在中間）
    assert(near(matrix->ambience().density, 0.5f) && near(matrix->ambience().speed, 0.5f));
    assert(near(rain->ambience().density, 0.5f) && near(snow->ambience().density, 0.5f));

    // X 鍵循環密度：中 → 密 → 疏 → 中
    const float expectDensity[] = {1.0f, 0.0f, 0.5f};
    for (float want : expectDensity) {
        matrix->onKey('X'); rain->onKey('X'); snow->onKey('X');
        assert(near(matrix->ambience().density, want));
        assert(near(rain->ambience().density, want));
        assert(near(snow->ambience().density, want));
    }
    // Matrix 的 Z 鍵循環落速；雨雪的落速固定
    const float expectSpeed[] = {1.0f, 0.0f, 0.5f};
    for (float want : expectSpeed) {
        matrix->onKey('Z');
        assert(near(matrix->ambience().speed, want));
    }
    rain->onKey('Z'); snow->onKey('Z');
    assert(near(rain->ambience().speed, 0.5f) && near(snow->ambience().speed, 0.5f));

    // 呼叫 ambience() 不影響模擬（不消耗隨機數）
    std::srand(5); const int r1 = std::rand();
    std::srand(5); matrix->ambience(); rain->ambience(); snow->ambience(); assert(std::rand() == r1);

    // AudioParams
    wind.cur = -0.25f;
    rain->onKey('X');   // 密度 → 密
    AudioParams p = makeAudioParams(1, *rain, wind, true);
    assert(p.scene == 1 && near(p.density, rain->ambience().density) && near(p.speed, 0.5f));
    assert(near(p.wind, -0.25f) && p.muted);
    assert(!makeAudioParams(0, *matrix, wind, false).muted);

    puts("ambience / AudioParams: all asserts passed");
    return 0;
}
