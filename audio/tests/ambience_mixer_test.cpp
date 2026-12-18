// AmbienceMixer 的測試：離線渲染，檢查有聲、有界、平滑、靜音、風向 pan、場景淡入淡出。
// 用法：g++ -std=c++17 -Iinclude -Isrc tests/ambience_mixer_test.cpp src/ambience_mixer.cpp -o build/mixer_test  （在 audio/ 下）
#include <cmath>
#include <cstdio>
#include <limits>
#include <vector>

#include "ambience_mixer.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

constexpr float SR = 48000.0f;

struct Stats { double rmsL = 0, rmsR = 0, peak = 0; bool finite = true; };

// 渲染 seconds 秒並統計；buf 用 1024 畫格一塊，模擬真實的 callback 大小
static Stats run(AmbienceMixer& m, float seconds) {
    Stats s;
    const int total = static_cast<int>(seconds * SR);
    std::vector<float> buf(2 * 1024);
    double sl = 0, sr = 0;
    for (int done = 0; done < total;) {
        const int n = total - done < 1024 ? total - done : 1024;
        m.render(buf.data(), n);
        for (int i = 0; i < n; ++i) {
            const float l = buf[2 * i], r = buf[2 * i + 1];
            if (!std::isfinite(l) || !std::isfinite(r)) s.finite = false;
            sl += double(l) * l; sr += double(r) * r;
            s.peak = std::fmax(s.peak, std::fmax(std::fabs(l), std::fabs(r)));
        }
        done += n;
    }
    s.rmsL = std::sqrt(sl / total); s.rmsR = std::sqrt(sr / total);
    return s;
}

static AudioState st(std::size_t scene, float density, float speed, float wind, bool muted = false) {
    AudioState s; s.scene = scene; s.density = density; s.speed = speed; s.wind = wind; s.muted = muted;
    return s;
}

// 讓平滑值趨穩：先渲染 8 秒丟掉
static void settle(AmbienceMixer& m) { run(m, 8.0f); }

int main() {
    // 1. 每個場景：有聲、有界、沒有 NaN
    for (std::size_t sc = 0; sc < 3; ++sc) {
        AmbienceMixer m(SR);
        m.setTarget(st(sc, 0.5f, 0.5f, 0.0f));
        settle(m);
        const Stats s = run(m, 3.0f);
        std::printf("scene %zu: rmsL=%.4f rmsR=%.4f peak=%.3f\n", sc, s.rmsL, s.rmsR, s.peak);
        CHECK(s.finite);
        CHECK(s.peak <= 1.0);
        CHECK(s.rmsL > 0.005 && s.rmsR > 0.005);   // 不是靜音
        CHECK(s.rmsL < 0.5 && s.rmsR < 0.5);       // 也沒有爆
    }

    // 2. 靜音：淡出後幾乎無聲；取消靜音後回來
    {
        AmbienceMixer m(SR);
        m.setTarget(st(1, 0.7f, 0.5f, 0.0f));
        settle(m);
        m.setTarget(st(1, 0.7f, 0.5f, 0.0f, true));
        run(m, 2.0f);
        const Stats mute = run(m, 1.0f);
        CHECK(mute.peak < 1e-3);
        m.setTarget(st(1, 0.7f, 0.5f, 0.0f, false));
        run(m, 2.0f);
        CHECK(run(m, 1.0f).rmsL > 0.005);
    }

    // 3. 平滑：目標跳變時，平滑值不會瞬間到位，也最終會到位
    {
        MixerTuning t; t.densityTau = 1.0f;
        AmbienceMixer m(SR, t);
        m.setTarget(st(1, 0.0f, 0.5f, 0.0f));
        settle(m);
        CHECK(m.density() < 0.01f);
        m.setTarget(st(1, 1.0f, 0.5f, 0.0f));
        run(m, 0.1f);
        CHECK(m.density() > 0.05f && m.density() < 0.2f);   // 約 1 - exp(-0.1) ≈ 0.095
        run(m, 10.0f);
        CHECK(m.density() > 0.99f);
    }

    // 4. 密度：Rain 的密度越高越大聲；Matrix 也是
    for (std::size_t sc = 0; sc < 2; ++sc) {
        AmbienceMixer lo(SR), hi(SR);
        lo.setTarget(st(sc, 0.0f, 0.5f, 0.0f)); hi.setTarget(st(sc, 1.0f, 0.5f, 0.0f));
        settle(lo); settle(hi);
        const Stats a = run(lo, 4.0f), b = run(hi, 4.0f);
        std::printf("scene %zu density: lo=%.4f hi=%.4f\n", sc, a.rmsL, b.rmsL);
        CHECK(b.rmsL > a.rmsL * 1.2);
    }

    // 5. 風向 pan：Rain 風往右吹 → 右聲道比左聲道大；往左則相反；無風大致對稱
    {
        AmbienceMixer R(SR), L(SR), Z(SR);
        R.setTarget(st(1, 0.1f, 0.5f, 1.0f)); L.setTarget(st(1, 0.1f, 0.5f, -1.0f)); Z.setTarget(st(1, 0.1f, 0.5f, 0.0f));
        settle(R); settle(L); settle(Z);
        const Stats r = run(R, 6.0f), l = run(L, 6.0f), z = run(Z, 6.0f);
        std::printf("wind pan: R(%.4f,%.4f) L(%.4f,%.4f) 0(%.4f,%.4f)\n", r.rmsL, r.rmsR, l.rmsL, l.rmsR, z.rmsL, z.rmsR);
        CHECK(r.rmsR > r.rmsL * 1.15);
        CHECK(l.rmsL > l.rmsR * 1.15);
        CHECK(std::fabs(z.rmsL - z.rmsR) < 0.15 * z.rmsL);
    }

    // 6. 場景切換：淡入淡出，不是瞬間切
    {
        AmbienceMixer m(SR);
        m.setTarget(st(0, 0.5f, 0.5f, 0.0f));
        settle(m);
        CHECK(m.sceneGain(0) > 0.99f && m.sceneGain(1) < 0.01f);
        m.setTarget(st(1, 0.5f, 0.5f, 0.0f));
        run(m, 0.05f);
        CHECK(m.sceneGain(1) < 0.2f && m.sceneGain(0) > 0.8f);
        run(m, 12.0f);
        CHECK(m.sceneGain(1) > 0.99f && m.sceneGain(0) < 0.01f);
    }

    // 7. 壞輸入：NaN/Inf 沿用上一個值；超出範圍夾住；場景索引超界 → 全部淡出；都不會出 NaN
    {
        AmbienceMixer m(SR);
        m.setTarget(st(1, 0.6f, 0.4f, 0.3f));
        const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
        m.setTarget(st(1, nan, inf, -inf));
        settle(m);
        CHECK(std::fabs(m.density() - 0.6f) < 0.01f && std::fabs(m.speed() - 0.4f) < 0.01f && std::fabs(m.wind() - 0.3f) < 0.01f);
        m.setTarget(st(1, 5.0f, -3.0f, 9.0f));
        settle(m);
        CHECK(m.density() > 0.99f && m.speed() < 0.01f && m.wind() > 0.99f);
        CHECK(run(m, 2.0f).finite);
        m.setTarget(st(99, 0.5f, 0.5f, 0.0f));
        run(m, 14.0f);
        CHECK(run(m, 1.0f).peak < 1e-3);
    }

    // 8. 確定性：同樣的種子與輸入 → 完全相同的輸出
    {
        AmbienceMixer a(SR, {}, 7), b(SR, {}, 7);
        std::vector<float> x(2 * 4096), y(2 * 4096);
        a.setTarget(st(2, 0.8f, 0.5f, 0.0f)); b.setTarget(st(2, 0.8f, 0.5f, 0.0f));
        a.render(x.data(), 4096); b.render(y.data(), 4096);
        CHECK(x == y);
    }

    // 9. 極端：總音量拉滿、密度與風力都最大，輸出仍然有界
    {
        MixerTuning t; t.master = 1.0f;
        for (std::size_t sc = 0; sc < 3; ++sc) {
            AmbienceMixer m(SR, t);
            m.setTarget(st(sc, 1.0f, 1.0f, 1.0f));
            settle(m);
            const Stats s = run(m, 3.0f);
            CHECK(s.finite && s.peak <= 1.0);
        }
    }

    if (failures == 0) std::printf("ambience_mixer_test: all passed\n");
    return failures == 0 ? 0 : 1;
}
