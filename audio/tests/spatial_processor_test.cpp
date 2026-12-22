// SpatialProcessor（路線 B）的單元測試：完全不讀音檔，用程式產生的訊號驗證
// 低通、中側寬度（含單聲道保護）、殘響尾巴與衰減、有界／確定性、連續掃動無爆音、靜音淡出入與 CPU 負擔。
#include <chrono>
#include <cmath>
#include <cstdio>
#include <limits>
#include <vector>

#include "spatial_processor.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

constexpr float SR = 48000.0f;
constexpr double kTwoPi = 6.283185307179586;

static AudioState st(float density, bool muted = false) {
    AudioState s;
    s.density = density;
    s.muted = muted;
    return s;
}

static std::vector<float> makeSine(int frames, float freqL, float freqR, float ampL = 0.5f, float ampR = 0.5f) {
    std::vector<float> buf(static_cast<std::size_t>(frames) * 2);
    for (int i = 0; i < frames; ++i) {
        buf[2 * i] = ampL * static_cast<float>(std::sin(kTwoPi * freqL * i / SR));
        buf[2 * i + 1] = ampR * static_cast<float>(std::sin(kTwoPi * freqR * i / SR));
    }
    return buf;
}

static void settle(SpatialProcessor& p, float seconds = 6.0f) {
    const int total = static_cast<int>(seconds * SR);
    std::vector<float> zero(2 * 1024, 0.0f), out(2 * 1024);
    for (int done = 0; done < total; done += 1024) {
        const int n = total - done < 1024 ? total - done : 1024;
        p.process(zero.data(), out.data(), n);
    }
}

static double rmsChannel(const std::vector<float>& buf, int ch) {
    const std::size_t frames = buf.size() / 2;
    double sum = 0.0;
    for (std::size_t i = 0; i < frames; ++i) {
        const double v = buf[2 * i + ch];
        sum += v * v;
    }
    return std::sqrt(sum / static_cast<double>(frames));
}

int main() {
    // 1. 低通：高頻正弦波（6 kHz）在低密度的能量明顯小於中密度；低頻（200 Hz）大致保留
    {
        SpatialTuning t;
        t.master = 1.0f;
        t.lowCutoffHz = 750.0f;
        t.lowGain = 1.0f;   // 單獨測濾波衰減，排除音量倍率影響
        t.densityTau = 0.0f;
        t.muteTau = 0.0f;

        SpatialProcessor pLow(SR, t), pMid(SR, t);
        pLow.setTarget(st(0.0f));
        pMid.setTarget(st(0.5f));
        settle(pLow, 0.2f);
        settle(pMid, 0.2f);

        const int N = static_cast<int>(SR * 0.5f);
        const auto hiIn = makeSine(N, 6000.0f, 6000.0f);
        std::vector<float> hiLow(hiIn.size()), hiMid(hiIn.size());
        pLow.process(hiIn.data(), hiLow.data(), N);
        pMid.process(hiIn.data(), hiMid.data(), N);
        const double rmsHiLow = rmsChannel(hiLow, 0);
        const double rmsHiMid = rmsChannel(hiMid, 0);
        std::printf("lowpass 6kHz: low=%.4f mid=%.4f\n", rmsHiLow, rmsHiMid);
        CHECK(rmsHiLow < rmsHiMid * 0.15);

        const auto loIn = makeSine(N, 200.0f, 200.0f);
        std::vector<float> loLow(loIn.size()), loMid(loIn.size());
        pLow.process(loIn.data(), loLow.data(), N);
        pMid.process(loIn.data(), loMid.data(), N);
        CHECK(rmsChannel(loLow, 0) > rmsChannel(loMid, 0) * 0.85);
    }

    // 2. 中側寬度：左右不同訊號在高密度時左右差大於中密度；單聲道訊號不被破壞
    {
        SpatialTuning t;
        t.master = 1.0f;
        t.highWidth = 1.6f;
        t.highReverb = 0.0f;   // 單獨測寬度，排除殘響影響
        t.densityTau = 0.0f;
        t.muteTau = 0.0f;

        SpatialProcessor pMid(SR, t), pHigh(SR, t);
        pMid.setTarget(st(0.5f));
        pHigh.setTarget(st(1.0f));
        settle(pMid, 0.1f);
        settle(pHigh, 0.1f);

        const int N = 4096;
        const auto stereoIn = makeSine(N, 440.0f, 440.0f, 0.5f, 0.0f);   // 只有左聲道有訊號
        std::vector<float> outMid(stereoIn.size()), outHigh(stereoIn.size());
        pMid.process(stereoIn.data(), outMid.data(), N);
        pHigh.process(stereoIn.data(), outHigh.data(), N);

        auto sideRms = [](const std::vector<float>& b) {
            const std::size_t n = b.size() / 2;
            double s = 0.0;
            for (std::size_t i = 0; i < n; ++i) {
                const double d = b[2 * i] - b[2 * i + 1];
                s += d * d;
            }
            return std::sqrt(s / static_cast<double>(n));
        };
        const double sMid = sideRms(outMid), sHigh = sideRms(outHigh);
        std::printf("stereo side rms: mid=%.4f high=%.4f\n", sMid, sHigh);
        CHECK(sHigh > sMid * 1.4);

        // 單聲道輸入（L == R）：高密度不能造成 L/R 失衡或大幅衰減
        const auto monoIn = makeSine(N, 440.0f, 440.0f, 0.4f, 0.4f);
        std::vector<float> monoHigh(monoIn.size());
        pHigh.process(monoIn.data(), monoHigh.data(), N);
        CHECK(sideRms(monoHigh) < 1e-6);
        CHECK(std::fabs(rmsChannel(monoHigh, 0) - rmsChannel(monoIn, 0)) < 0.03);
    }

    // 3. 殘響：脈衝輸入後，高密度有拖長尾巴，且最後衰減為零
    {
        SpatialTuning t;
        t.master = 1.0f;
        t.highReverb = 0.5f;
        t.reverbRoom = 0.80f;
        t.densityTau = 0.0f;
        t.muteTau = 0.0f;

        SpatialProcessor p(SR, t);
        p.setTarget(st(1.0f));
        settle(p, 0.1f);

        const int total = static_cast<int>(SR * 8.0f);
        std::vector<float> in(static_cast<std::size_t>(total) * 2, 0.0f);
        in[0] = 1.0f;
        in[1] = 1.0f;
        std::vector<float> out(in.size());
        p.process(in.data(), out.data(), total);

        // 50ms ~ 500ms 應有明顯殘響尾巴
        double tailPeak = 0.0;
        for (int i = static_cast<int>(SR * 0.05f); i < static_cast<int>(SR * 0.5f); ++i)
            tailPeak = std::fmax(tailPeak, std::fmax(std::fabs(out[2 * i]), std::fabs(out[2 * i + 1])));
        // 7s ~ 8s 應已衰減回近乎零
        double endPeak = 0.0;
        for (int i = static_cast<int>(SR * 7.0f); i < total; ++i)
            endPeak = std::fmax(endPeak, std::fmax(std::fabs(out[2 * i]), std::fabs(out[2 * i + 1])));
        std::printf("reverb impulse: tailPeak=%.4f endPeak=%.6f\n", tailPeak, endPeak);
        CHECK(tailPeak > 0.01);
        CHECK(endPeak < 1e-4);
    }

    // 4. 有界、無 NaN、確定性（含壞輸入）
    {
        SpatialProcessor a(SR), b(SR);
        const int N = 4096;
        auto in = makeSine(N, 330.0f, 550.0f, 0.9f, 0.9f);
        std::vector<float> oa(in.size()), ob(in.size());
        a.setTarget(st(1.0f));
        b.setTarget(st(1.0f));
        a.process(in.data(), oa.data(), N);
        b.process(in.data(), ob.data(), N);
        CHECK(oa == ob);

        // 塞入 NaN / Inf 與超界目標
        const float nan = std::numeric_limits<float>::quiet_NaN();
        const float inf = std::numeric_limits<float>::infinity();
        in[10] = nan;
        in[11] = inf;
        a.setTarget(st(nan));
        a.setTarget(st(99.0f));
        a.process(in.data(), oa.data(), N);
        bool ok = true;
        for (float v : oa) {
            if (!std::isfinite(v) || v < -1.0f || v > 1.0f) { ok = false; break; }
        }
        CHECK(ok);
    }

    // 5. 密度連續掃動無爆音：連續正弦波上 0 -> 1 -> 0 掃動，相鄰取樣差不超標
    {
        SpatialTuning t;
        t.master = 0.8f;
        t.densityTau = 0.4f;
        SpatialProcessor p(SR, t);
        p.setTarget(st(0.0f));
        settle(p, 2.0f);

        const int seg = static_cast<int>(SR * 1.0f);
        const auto tone = makeSine(seg * 3, 440.0f, 440.0f, 0.4f, 0.4f);
        std::vector<float> out(tone.size());

        p.setTarget(st(0.0f));
        p.process(tone.data(), out.data(), seg);
        p.setTarget(st(1.0f));
        p.process(tone.data() + 2 * seg, out.data() + 2 * seg, seg);
        p.setTarget(st(0.0f));
        p.process(tone.data() + 4 * seg, out.data() + 4 * seg, seg);

        float maxDelta = 0.0f;
        for (int i = 1; i < seg * 3; ++i) {
            maxDelta = std::fmax(maxDelta, std::fabs(out[2 * i] - out[2 * (i - 1)]));
            maxDelta = std::fmax(maxDelta, std::fabs(out[2 * i + 1] - out[2 * (i - 1) + 1]));
        }
        // 440 Hz @ 48 kHz 振幅 0.4 的最大理論單步斜率約 0.023；若無爆音應遠小於 0.15
        std::printf("sweep max sample delta=%.5f\n", maxDelta);
        CHECK(maxDelta < 0.15f);
    }

    // 6. 靜音：淡出到底近乎無聲，取消靜音後回來
    {
        SpatialProcessor p(SR);
        p.setTarget(st(0.5f, false));
        settle(p, 2.0f);
        p.setTarget(st(0.5f, true));
        settle(p, 2.0f);
        const auto in = makeSine(4096, 440.0f, 440.0f);
        std::vector<float> out(in.size());
        p.process(in.data(), out.data(), 4096);
        CHECK(rmsChannel(out, 0) < 1e-3);

        p.setTarget(st(0.5f, false));
        settle(p, 2.0f);
        p.process(in.data(), out.data(), 4096);
        CHECK(rmsChannel(out, 0) > 0.1);
    }

    // 7. 效能參考：計算 10 秒 48 kHz 立體聲耗時（印出給人工觀察 CPU 負擔）
    {
        SpatialProcessor p(SR);
        p.setTarget(st(1.0f));
        const int blocks = 480;   // 480 * 1000 = 480,000 frames = 10 秒
        const auto in = makeSine(1000, 440.0f, 550.0f);
        std::vector<float> out(in.size());
        const auto t0 = std::chrono::steady_clock::now();
        for (int b = 0; b < blocks; ++b) p.process(in.data(), out.data(), 1000);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        std::printf("perf: 10s audio processed in %.1f ms (%.2f%% of 1 core)\n", ms, ms / 100.0);
    }

    if (failures == 0) std::printf("spatial_processor_test: all passed\n");
    return failures == 0 ? 0 : 1;
}
