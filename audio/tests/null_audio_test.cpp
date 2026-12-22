// NullAudio 與 makeAudio() 的測試：永遠拿得到可用物件，任何狀態都不會出事。
// 用法：g++ -std=c++17 -Iaudio/include audio/tests/null_audio_test.cpp audio/src/audio.cpp -o null_audio_test
#include <cstdio>
#include <limits>

#include "audio.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

int main() {
    std::unique_ptr<IAudio> a = makeAudio();
    CHECK(a != nullptr);

    AudioState s;
    CHECK(s.scene == 0 && s.density == 0.5f && s.speed == 0.5f && s.wind == 0.0f && !s.muted);

    // 一般狀態、極端值（0 幀時間、超大 dt、NaN、靜音）都要安全地吞掉
    a->update(0.066f, s);
    a->update(0.0f, s);
    a->update(1e9f, s);
    s.density = std::numeric_limits<float>::quiet_NaN();
    s.wind = -1.0f;
    s.muted = true;
    s.scene = 99;
    a->update(0.066f, s);

    NullAudio n;
    IAudio& i = n;
    i.update(0.1f, s);
    CHECK(i.exitHint() == nullptr);

    NullAudio hinted("missing music");
    CHECK(hinted.exitHint() != nullptr);

    if (failures == 0) std::printf("null_audio_test: all passed\n");
    return failures == 0 ? 0 : 1;
}
