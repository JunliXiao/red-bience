// 外殼到音效模組的橋接：AudioParams → AudioState 每個欄位都要對得上，
// 並用會記錄呼叫的假 IAudio 確認 update 收到的就是場景/風/靜音的實際狀態。
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "core/audio_params.h"
#include "core/wind.cpp"
#include "scenes/matrix_scene.cpp"
#include "scenes/rain_scene.cpp"

struct RecordingAudio final : IAudio {
    int calls = 0;
    float lastDt = -1.0f;
    AudioState last;
    void update(float dt, const AudioState& s) override { ++calls; lastDt = dt; last = s; }
};

int main() {
    std::srand(1);

    // 每個欄位用互不相同的值，欄位對調或漏轉都會被抓到
    AudioParams p;
    p.scene = 2; p.density = 0.25f; p.speed = 0.75f; p.wind = -0.5f; p.muted = true;
    const AudioState s = toAudioState(p);
    assert(s.scene == 2 && s.density == 0.25f && s.speed == 0.75f && s.wind == -0.5f && s.muted);

    // 預設值也要一致，不能有欄位被悄悄改掉
    const AudioState d = toAudioState(AudioParams{});
    assert(d.scene == 0 && d.density == 0.5f && d.speed == 0.5f && d.wind == 0.0f && !d.muted);

    // 經過假音效：和 main.cpp 每幀做的事一樣
    Wind wind;
    Density density;
    wind.cur = 0.6f;
    auto rain = makeRainScene(wind, density);
    RecordingAudio rec;
    IAudio& audio = rec;
    audio.update(0.066f, toAudioState(makeAudioParams(1, *rain, wind, true)));
    assert(rec.calls == 1 && std::fabs(rec.lastDt - 0.066f) < 1e-6f);
    assert(rec.last.scene == 1 && rec.last.muted);
    assert(std::fabs(rec.last.wind - 0.6f) < 1e-6f);
    assert(std::fabs(rec.last.density - rain->ambience().density) < 1e-6f);
    assert(std::fabs(rec.last.speed - rain->ambience().speed) < 1e-6f);

    // 取消靜音、換場景後，狀態要跟著變
    auto matrix = makeMatrixScene(density);
    audio.update(0.1f, toAudioState(makeAudioParams(0, *matrix, wind, false)));
    assert(rec.calls == 2 && rec.last.scene == 0 && !rec.last.muted);

    puts("audio bridge: all asserts passed");
    return 0;
}
