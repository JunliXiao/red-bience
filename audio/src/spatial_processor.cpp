#include "spatial_processor.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kMaxCutoffHz = 18000.0f;

// Jezar Freeverb 經典延遲長度（44.1 kHz 基準，建構時依實際 sampleRate 縮放）
constexpr int kCombTunings[8] = {1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617};
constexpr int kAllpassTunings[4] = {556, 441, 341, 225};
constexpr int kStereoSpread = 23;

float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

float finiteOr(float v, float fallback) { return std::isfinite(v) ? v : fallback; }

// 防 Denormal（避免 Intel x86 處理極小浮點數時效能驟降）
inline float flushDenormal(float x) { return std::fabs(x) < 1e-20f ? 0.0f : x; }

int scaleDelay(int samplesAt44100, float sr) {
    const int n = static_cast<int>(std::lround(static_cast<double>(samplesAt44100) * sr / 44100.0));
    return n > 1 ? n : 1;
}

}  // namespace

float SpatialProcessor::Comb::process(float input, float feedback, float damp1, float damp2) {
    const float out = buf[idx];
    filterStore = flushDenormal(out * damp2 + filterStore * damp1);
    buf[idx] = flushDenormal(input + filterStore * feedback);
    if (++idx >= static_cast<int>(buf.size())) idx = 0;
    return out;
}

float SpatialProcessor::Allpass::process(float input) {
    const float bufOut = buf[idx];
    const float out = -input + bufOut;
    buf[idx] = flushDenormal(input + bufOut * 0.5f);
    if (++idx >= static_cast<int>(buf.size())) idx = 0;
    return out;
}

SpatialProcessor::SpatialProcessor(float sampleRate, SpatialTuning tuning)
    : sr_(sampleRate > 1000.0f ? sampleRate : 48000.0f) {
    setTuning(tuning);

    // 殘響輸入端 ~160 Hz 高通，避免低頻在殘響裡變糊
    revHpAlpha_ = 1.0f - std::exp(-2.0f * kPi * 160.0f / sr_);

    for (int i = 0; i < kNumCombs; ++i) {
        combL_[i].buf.assign(static_cast<std::size_t>(scaleDelay(kCombTunings[i], sr_)), 0.0f);
        combR_[i].buf.assign(static_cast<std::size_t>(scaleDelay(kCombTunings[i] + kStereoSpread, sr_)), 0.0f);
    }
    for (int i = 0; i < kNumAllpasses; ++i) {
        apL_[i].buf.assign(static_cast<std::size_t>(scaleDelay(kAllpassTunings[i], sr_)), 0.0f);
        apR_[i].buf.assign(static_cast<std::size_t>(scaleDelay(kAllpassTunings[i] + kStereoSpread, sr_)), 0.0f);
    }
}

void SpatialProcessor::setTuning(const SpatialTuning& t) {
    tuning_.lowCutoffHz = clampf(finiteOr(t.lowCutoffHz, tuning_.lowCutoffHz), 80.0f, 12000.0f);
    tuning_.lowGain = clampf(finiteOr(t.lowGain, tuning_.lowGain), 0.0f, 1.0f);
    tuning_.highWidth = clampf(finiteOr(t.highWidth, tuning_.highWidth), 0.0f, 3.0f);
    tuning_.highReverb = clampf(finiteOr(t.highReverb, tuning_.highReverb), 0.0f, 1.0f);
    tuning_.reverbRoom = clampf(finiteOr(t.reverbRoom, tuning_.reverbRoom), 0.0f, 0.95f);
    tuning_.reverbDamp = clampf(finiteOr(t.reverbDamp, tuning_.reverbDamp), 0.0f, 1.0f);
    tuning_.densityTau = clampf(finiteOr(t.densityTau, tuning_.densityTau), 0.0f, 30.0f);
    tuning_.muteTau = clampf(finiteOr(t.muteTau, tuning_.muteTau), 0.0f, 30.0f);
    tuning_.master = clampf(finiteOr(t.master, tuning_.master), 0.0f, 1.0f);
}

void SpatialProcessor::setTarget(const AudioState& s) {
    tDensity_ = clampf(finiteOr(s.density, tDensity_), 0.0f, 1.0f);
    tMuted_ = s.muted;
}

float SpatialProcessor::coefFor(float tau) const {
    if (!(tau > 1e-4f)) return 1.0f;
    return 1.0f - std::exp(-1.0f / (tau * sr_));
}

void SpatialProcessor::process(const float* in, float* out, int frames) {
    if (frames <= 0) return;

    const float aDen = coefFor(tuning_.densityTau);
    const float aMute = coefFor(tuning_.muteTau);
    const float master = tuning_.master;

    const float maxCut = std::min(kMaxCutoffHz, sr_ * 0.45f);
    const float minCut = std::min(tuning_.lowCutoffHz, maxCut);
    const float logMinCut = std::log(minCut);
    const float logSpan = std::log(maxCut) - logMinCut;

    // Freeverb 內部參數（room 0~0.95 映射到 0.55~0.95，確保自然殘響且一定衰減到零）
    const float feedback = 0.55f + 0.40f * (tuning_.reverbRoom / 0.95f);
    const float damp1 = tuning_.reverbDamp * 0.7f;
    const float damp2 = 1.0f - damp1;
    constexpr float kRevInputGain = 0.035f;   // 8 個 comb 並聯後的經驗正規化增益
    constexpr float kSvfK = 1.41421356f;      // Butterworth Q = 0.7071，通帶平坦無共振峰

    for (int i = 0; i < frames; ++i) {
        density_ += (tDensity_ - density_) * aDen;
        muteGain_ += ((tMuted_ ? 0.0f : 1.0f) - muteGain_) * aMute;

        const float rawL = finiteOr(in[2 * i], 0.0f);
        const float rawR = finiteOr(in[2 * i + 1], 0.0f);

        // ---- 1. 低密度（0 ~ 0.5）：對數掃頻 TPT State-Variable 低通濾波＋音量微收 ----
        const float tLow = clampf((0.5f - density_) * 2.0f, 0.0f, 1.0f);
        const float fc = std::exp(logMinCut + (1.0f - tLow) * logSpan);
        const float g = std::tan(kPi * fc / sr_);
        const float a1 = 1.0f / (1.0f + g * (g + kSvfK));
        const float a2 = g * a1;
        const float a3 = g * a2;

        const float v3L = rawL - svfIc2L_;
        const float v1L = a1 * svfIc1L_ + a2 * v3L;
        const float v2L = svfIc2L_ + a2 * svfIc1L_ + a3 * v3L;
        svfIc1L_ = flushDenormal(2.0f * v1L - svfIc1L_);
        svfIc2L_ = flushDenormal(2.0f * v2L - svfIc2L_);

        const float v3R = rawR - svfIc2R_;
        const float v1R = a1 * svfIc1R_ + a2 * v3R;
        const float v2R = svfIc2R_ + a2 * svfIc1R_ + a3 * v3R;
        svfIc1R_ = flushDenormal(2.0f * v1R - svfIc1R_);
        svfIc2R_ = flushDenormal(2.0f * v2R - svfIc2R_);

        // tLow == 0（中～高密度）時完全直通原音，避免高頻有任何相位或幅度染色；
        // tLow 從 0 → 0.15 快速平滑切入濾波器，避免跳變
        const float lpMix = clampf(tLow * 6.0f, 0.0f, 1.0f);
        const float vol = 1.0f - tLow * (1.0f - tuning_.lowGain);
        float l = (rawL + (v2L - rawL) * lpMix) * vol;
        float r = (rawR + (v2R - rawR) * lpMix) * vol;

        // ---- 2. 高密度（0.5 ~ 1.0）：中側立體聲寬度＋演算法立體聲殘響 ----
        const float tHigh = clampf((density_ - 0.5f) * 2.0f, 0.0f, 1.0f);

        // 中側寬度：mono 訊號（l == r）的 side = 0，完全不被破壞
        const float width = 1.0f + tHigh * (tuning_.highWidth - 1.0f);
        const float mid = 0.5f * (l + r);
        const float side = 0.5f * (l - r) * width;
        l = mid + side;
        r = mid - side;

        // 殘響始終運轉（切回中密度時尾巴自然收斂，不生硬截斷），濕音比例由 tHigh 控制
        revHpL_ = flushDenormal(revHpL_ + (rawL - revHpL_) * revHpAlpha_);
        revHpR_ = flushDenormal(revHpR_ + (rawR - revHpR_) * revHpAlpha_);
        const float revInL = (rawL - revHpL_) * kRevInputGain;
        const float revInR = (rawR - revHpR_) * kRevInputGain;
        // 輕微交叉餵入，讓單側聲音也能在雙耳空間裡自然散開
        const float sendL = revInL * 0.7f + revInR * 0.3f;
        const float sendR = revInR * 0.7f + revInL * 0.3f;

        float wetL = 0.0f, wetR = 0.0f;
        for (int c = 0; c < kNumCombs; ++c) {
            wetL += combL_[c].process(sendL, feedback, damp1, damp2);
            wetR += combR_[c].process(sendR, feedback, damp1, damp2);
        }
        for (int a = 0; a < kNumAllpasses; ++a) {
            wetL = apL_[a].process(wetL);
            wetR = apR_[a].process(wetR);
        }

        const float wetGain = tHigh * tuning_.highReverb;
        l += wetL * wetGain;
        r += wetR * wetGain;

        // ---- 3. 總音量、靜音平滑與軟限幅（保證落在 [-1, 1]）----
        const float gain = master * muteGain_;
        out[2 * i] = std::tanh(l * gain);
        out[2 * i + 1] = std::tanh(r * gain);
    }
}
