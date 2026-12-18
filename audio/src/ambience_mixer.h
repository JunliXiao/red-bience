// 環境音混音核心：純 DSP，不碰任何音訊裝置 API，所以可以離線渲染、單元測試。
// 目前的聲音都是程式合成的暫代音（之後可換成載入檔案的 stem，介面不變）。
// 非執行緒安全：setTarget 與 render 要由同一個執行緒呼叫，或由外層自行保護。
#pragma once

#include <cstdint>

#include "audio.h"

// 平滑時間常數（秒）：指數趨近，越大越慢。這些就是計畫裡的 volTau / panTau 一類的旋鈕。
struct MixerTuning {
    float densityTau = 0.8f;   // 密度（音量、亮度、事件頻率）
    float speedTau = 0.8f;     // 快慢
    float windTau = 0.5f;      // 風（左右平衡與風聲音量）
    float sceneTau = 1.5f;     // 場景切換的淡入淡出
    float muteTau = 0.15f;     // 靜音
    float master = 0.5f;       // 總音量（0 ~ 1）
};

class AmbienceMixer {
public:
    static constexpr int kScenes = 3;   // 0 Matrix、1 Rain、2 Snow（與 makeAllScenes 的順序一致）

    explicit AmbienceMixer(float sampleRate, MixerTuning tuning = {}, std::uint32_t seed = 1);

    // 換平滑常數與總音量（下一個 render 起生效）
    void setTuning(const MixerTuning& t) { tuning_ = t; }

    // 設定目標狀態。非有限值（NaN/Inf）沿用上一個值；範圍會被夾住；scene 超出範圍代表全部淡出。
    void setTarget(const AudioState& s);

    // 渲染 frames 個畫格的交錯立體聲（L,R,L,R...），輸出保證落在 [-1, 1]。
    void render(float* out, int frames);

    // 目前（平滑後）的值，給測試與 audio_lab 顯示用
    float density() const { return density_; }
    float speed() const { return speed_; }
    float wind() const { return wind_; }
    float sceneGain(int i) const { return sceneGain_[i]; }
    float muteGain() const { return muteGain_; }

private:
    float rnd();        // [-1, 1)
    float rnd01();      // [0, 1)
    float coefFor(float tau) const;

    void renderMatrix(float& l, float& r);
    void renderRain(float& l, float& r);
    void renderSnow(float& l, float& r);

    float sr_;
    MixerTuning tuning_;
    std::uint32_t rng_;

    // 目標
    int targetScene_ = 0;
    float tDensity_ = 0.5f, tSpeed_ = 0.5f, tWind_ = 0.0f;
    bool tMuted_ = false;

    // 平滑後的值
    float density_ = 0.5f, speed_ = 0.5f, wind_ = 0.0f;
    float sceneGain_[kScenes] = {0, 0, 0};
    float muteGain_ = 0.0f;   // 從靜音淡入，啟動時不會突然爆一聲

    // 合成器內部狀態
    double phase_[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    float lfo_ = 0.0f;
    float arpEnv_ = 0.0f, arpFreq_ = 440.0f;
    double arpPhase_ = 0.0;
    float arpClock_ = 0.0f;
    float lpA_ = 0, lpB_ = 0, hpState_ = 0, hpPrev_ = 0;
    float dropEnv_ = 0, dropLp_ = 0;
    float windLp1_ = 0, windLp2_ = 0;
    double windLfo_ = 0.0;
    float bellEnv_[3] = {0, 0, 0};
    double bellPhase_[3] = {0, 0, 0};
    float bellFreq_[3] = {880, 1318.5f, 1760};
    int bellNext_ = 0;
};
