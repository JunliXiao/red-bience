#include "ambience_mixer.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr double kTwoPi = 6.283185307179586;

float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// 取一個有限值；不是有限值就回傳 fallback
float finiteOr(float v, float fallback) { return std::isfinite(v) ? v : fallback; }
}  // namespace

AmbienceMixer::AmbienceMixer(float sampleRate, MixerTuning tuning, std::uint32_t seed)
    : sr_(sampleRate > 1000.0f ? sampleRate : 48000.0f), tuning_(tuning), rng_(seed ? seed : 1u) {
    sceneGain_[0] = 1.0f;   // 一開始就是第 0 個場景，不從靜音淡入
}

float AmbienceMixer::rnd01() {
    rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;   // xorshift32
    return static_cast<float>(rng_ >> 8) * (1.0f / 16777216.0f);
}
float AmbienceMixer::rnd() { return rnd01() * 2.0f - 1.0f; }

float AmbienceMixer::coefFor(float tau) const {
    if (!(tau > 1e-4f)) return 1.0f;   // 幾乎瞬間
    return 1.0f - std::exp(-1.0f / (tau * sr_));
}

void AmbienceMixer::setTarget(const AudioState& s) {
    tDensity_ = clampf(finiteOr(s.density, tDensity_), 0.0f, 1.0f);
    tSpeed_ = clampf(finiteOr(s.speed, tSpeed_), 0.0f, 1.0f);
    tWind_ = clampf(finiteOr(s.wind, tWind_), -1.0f, 1.0f);
    tMuted_ = s.muted;
    targetScene_ = s.scene < static_cast<std::size_t>(kScenes) ? static_cast<int>(s.scene) : -1;
}

void AmbienceMixer::render(float* out, int frames) {
    const float aDen = coefFor(tuning_.densityTau), aSpd = coefFor(tuning_.speedTau);
    const float aWind = coefFor(tuning_.windTau), aScene = coefFor(tuning_.sceneTau);
    const float aMute = coefFor(tuning_.muteTau);
    const float master = clampf(tuning_.master, 0.0f, 1.0f);

    for (int i = 0; i < frames; ++i) {
        density_ += (tDensity_ - density_) * aDen;
        speed_ += (tSpeed_ - speed_) * aSpd;
        wind_ += (tWind_ - wind_) * aWind;
        muteGain_ += ((tMuted_ ? 0.0f : 1.0f) - muteGain_) * aMute;
        for (int k = 0; k < kScenes; ++k)
            sceneGain_[k] += ((k == targetScene_ ? 1.0f : 0.0f) - sceneGain_[k]) * aScene;

        float l = 0.0f, r = 0.0f;
        float sl, sr;
        if (sceneGain_[0] > 1e-4f) { sl = sr = 0; renderMatrix(sl, sr); l += sl * sceneGain_[0]; r += sr * sceneGain_[0]; }
        if (sceneGain_[1] > 1e-4f) { sl = sr = 0; renderRain(sl, sr);   l += sl * sceneGain_[1]; r += sr * sceneGain_[1]; }
        if (sceneGain_[2] > 1e-4f) { sl = sr = 0; renderSnow(sl, sr);   l += sl * sceneGain_[2]; r += sr * sceneGain_[2]; }

        const float g = master * muteGain_;
        out[2 * i] = std::tanh(l * g);        // 軟限幅：輸出保證在 [-1, 1]
        out[2 * i + 1] = std::tanh(r * g);
    }
}

// ---- Matrix：低沉的和弦底層 + 隨機琶音（速度決定節奏，密度決定音符機率與音量）----
void AmbienceMixer::renderMatrix(float& l, float& r) {
    static const float kPad[4] = {55.0f, 82.41f, 110.0f, 164.81f};
    lfo_ += static_cast<float>(kTwoPi * 0.11 / sr_);
    if (lfo_ > static_cast<float>(kTwoPi)) lfo_ -= static_cast<float>(kTwoPi);
    const float trem = 0.8f + 0.2f * std::sin(lfo_);

    float pl = 0.0f, pr = 0.0f;
    for (int k = 0; k < 4; ++k) {
        phase_[k] += kTwoPi * kPad[k] / sr_;
        phase_[k + 4] += kTwoPi * (kPad[k] + 0.35) / sr_;   // 輕微失諧 → 左右有拍頻
        if (phase_[k] > kTwoPi) phase_[k] -= kTwoPi;
        if (phase_[k + 4] > kTwoPi) phase_[k + 4] -= kTwoPi;
        pl += static_cast<float>(std::sin(phase_[k]));
        pr += static_cast<float>(std::sin(phase_[k + 4]));
    }
    l += pl * 0.05f * trem;
    r += pr * 0.05f * trem;

    // 琶音
    static const float kScale[7] = {220.0f, 261.63f, 329.63f, 392.0f, 440.0f, 523.25f, 659.25f};
    const float stepsPerSec = 1.5f + 6.0f * speed_;
    arpClock_ += stepsPerSec / sr_;
    if (arpClock_ >= 1.0f) {
        arpClock_ -= 1.0f;
        if (rnd01() < 0.15f + 0.85f * density_) {
            arpFreq_ = kScale[static_cast<int>(rnd01() * 7.0f) % 7];
            arpEnv_ = 1.0f;
        }
    }
    arpEnv_ *= std::exp(-1.0f / (0.22f * sr_));
    arpPhase_ += kTwoPi * arpFreq_ / sr_;
    if (arpPhase_ > kTwoPi) arpPhase_ -= kTwoPi;
    const float arp = static_cast<float>(std::sin(arpPhase_)) * arpEnv_ * (0.04f + 0.10f * density_);
    l += arp * 0.8f;
    r += arp * 1.0f;
}

// ---- Rain：雨幕（濾波雜訊）+ 雨滴（稀疏脈衝）+ 風聲（低頻雜訊，隨風向左右移動）----
void AmbienceMixer::renderRain(float& l, float& r) {
    // 雨幕：兩個通道各自的雜訊，高通去掉低頻、低通決定亮度（密度越大越亮）
    const float cut = 2500.0f + 4500.0f * density_;
    const float a = 1.0f - std::exp(-static_cast<float>(kTwoPi) * cut / sr_);
    const float nl = rnd(), nr = rnd();
    lpA_ += (nl - lpA_) * a;
    lpB_ += (nr - lpB_) * a;
    hpState_ += (lpA_ - hpState_) * 0.03f;     // 追蹤低頻成分再減掉 = 高通
    hpPrev_ += (lpB_ - hpPrev_) * 0.03f;
    const float bed = 0.04f + 0.30f * density_;
    l += (lpA_ - hpState_) * bed;
    r += (lpB_ - hpPrev_) * bed;

    // 雨滴：密度越大越頻繁
    if (rnd01() < (15.0f + 350.0f * density_) / sr_) dropEnv_ = 0.25f + 0.35f * rnd01();
    dropEnv_ *= std::exp(-1.0f / (0.004f * sr_));
    dropLp_ += (rnd() - dropLp_) * 0.35f;
    const float drop = dropLp_ * dropEnv_;
    const float dp = rnd01();
    l += drop * (0.5f + 0.5f * dp);
    r += drop * (1.0f - 0.5f * dp);

    // 風聲：低通雜訊 × 緩慢起伏；pan 跟著風向（風往右吹 → 右聲道大），音量隨風力
    windLp1_ += (rnd() - windLp1_) * 0.01f;
    windLp2_ += (windLp1_ - windLp2_) * 0.02f;
    windLfo_ += kTwoPi * 0.13 / sr_;
    if (windLfo_ > kTwoPi) windLfo_ -= kTwoPi;
    const float swell = 0.7f + 0.3f * static_cast<float>(std::sin(windLfo_));
    const float amt = 0.04f + 0.55f * std::fabs(wind_);
    const float w = windLp2_ * 6.0f * amt * swell * 0.25f;
    const float theta = (clampf(wind_, -1.0f, 1.0f) + 1.0f) * 0.25f * static_cast<float>(kTwoPi) * 0.5f;   // 0 ~ π/2
    l += w * std::cos(theta) * 1.414f;
    r += w * std::sin(theta) * 1.414f;
}

// ---- Snow：柔和的和弦 + 稀疏的鈴聲（密度決定鈴聲頻率）----
void AmbienceMixer::renderSnow(float& l, float& r) {
    static const float kChord[4] = {130.81f, 164.81f, 196.0f, 246.94f};   // Cmaj7
    lfo_ += static_cast<float>(kTwoPi * 0.07 / sr_);
    if (lfo_ > static_cast<float>(kTwoPi)) lfo_ -= static_cast<float>(kTwoPi);
    const float swell = 0.75f + 0.25f * std::sin(lfo_);

    float pl = 0.0f, pr = 0.0f;
    for (int k = 0; k < 4; ++k) {
        phase_[k] += kTwoPi * kChord[k] / sr_;
        phase_[k + 4] += kTwoPi * (kChord[k] * 1.002) / sr_;
        if (phase_[k] > kTwoPi) phase_[k] -= kTwoPi;
        if (phase_[k + 4] > kTwoPi) phase_[k + 4] -= kTwoPi;
        pl += static_cast<float>(std::sin(phase_[k]));
        pr += static_cast<float>(std::sin(phase_[k + 4]));
    }
    l += pl * 0.045f * swell;
    r += pr * 0.045f * swell;

    // 鈴聲：輪流使用三個發聲槽
    if (rnd01() < (0.15f + 1.6f * density_) / sr_) {
        bellNext_ = (bellNext_ + 1) % 3;
        bellEnv_[bellNext_] = 0.5f + 0.5f * rnd01();
        bellFreq_[bellNext_] = (rnd01() < 0.5f ? 880.0f : 1318.5f) * (rnd01() < 0.3f ? 2.0f : 1.0f);
    }
    for (int k = 0; k < 3; ++k) {
        bellEnv_[k] *= std::exp(-1.0f / (0.9f * sr_));
        bellPhase_[k] += kTwoPi * bellFreq_[k] / sr_;
        if (bellPhase_[k] > kTwoPi) bellPhase_[k] -= kTwoPi;
        const float b = static_cast<float>(std::sin(bellPhase_[k])) * bellEnv_[k] * 0.06f;
        const float p = 0.25f + 0.25f * static_cast<float>(k);   // 三個槽分散在左右
        l += b * (1.0f - p);
        r += b * p;
    }
}
