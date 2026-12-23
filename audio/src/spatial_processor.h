// 單檔即時空間處理器（路線 B）：純 DSP，不碰音訊裝置或檔案，可離線單元測試。
// 依密度（0 ~ 1）連續改變「遠近與空間感」：
//   低（0.0）：遠景、退到背景（平滑低通濾波＋略收音量）
//   中（0.5）：近景、原音（直通無染色）
//   高（1.0）：包圍、沉浸（中側立體聲加寬＋演算法立體聲殘響）
// 非執行緒安全：setTarget / setTuning 與 process 應由同一執行緒呼叫，或由外層保護。
#pragma once

#include <vector>

#include "audio.h"

struct SpatialTuning {
    float lowCutoffHz = 600.0f;   // 密度 = 0 時的低通截止頻率（Hz）
    float lowGain     = 0.70f;    // 密度 = 0 時的音量倍率（0 ~ 1）
    float highWidth   = 2.0f;     // 密度 = 1 時的中側立體聲寬度（1.0 = 原寬度）
    float highReverb  = 0.60f;    // 密度 = 1 時的立體聲殘響濕音比例（0 ~ 1）
    float reverbRoom  = 0.86f;    // 殘響房間大小／衰減（0 ~ 0.95）
    float reverbDamp  = 0.25f;    // 殘響高頻阻尼（0 ~ 1，越高越溫暖）
    float densityTau  = 0.8f;     // 密度平滑時間常數（秒）
    float muteTau     = 0.22f;    // 靜音平滑時間常數（秒）
    float master      = 0.5f;     // 總音量（0 ~ 1）
};

class SpatialProcessor {
public:
    explicit SpatialProcessor(float sampleRate, SpatialTuning tuning = {});

    void setTuning(const SpatialTuning& t);

    // 設定目標狀態（只使用 density 與 muted；非有限值沿用上一個值、超出範圍夾住）
    void setTarget(const AudioState& s);

    // 處理 frames 個交錯立體聲畫格（in 與 out 可指向同一塊緩衝區），保證輸出落在 [-1, 1]。
    // 執行期間不配置任何記憶體。
    void process(const float* in, float* out, int frames);

    float density() const { return density_; }
    float muteGain() const { return muteGain_; }

private:
    struct Comb {
        std::vector<float> buf;
        int idx = 0;
        float filterStore = 0.0f;
        float process(float input, float feedback, float damp1, float damp2);
    };

    struct Allpass {
        std::vector<float> buf;
        int idx = 0;
        float process(float input);
    };

    static constexpr int kNumCombs = 8;
    static constexpr int kNumAllpasses = 4;

    float coefFor(float tau) const;

    float sr_;
    SpatialTuning tuning_;

    // 目標與平滑狀態
    float tDensity_ = 0.5f;
    bool  tMuted_ = false;
    float density_ = 0.5f;
    float muteGain_ = 0.0f;   // 從靜音淡入，啟動時不會突然爆一聲

    // TPT State-Variable 低通濾波器狀態（左／右各一組）
    float svfIc1L_ = 0.0f, svfIc2L_ = 0.0f;
    float svfIc1R_ = 0.0f, svfIc2R_ = 0.0f;

    // 殘響輸入端一階高通（避免低頻淤積在殘響尾巴裡）
    float revHpL_ = 0.0f, revHpR_ = 0.0f;
    float revHpAlpha_ = 0.02f;

    // 立體聲 Freeverb（所有延遲線皆於建構時配置完畢）
    Comb    combL_[kNumCombs];
    Comb    combR_[kNumCombs];
    Allpass apL_[kNumAllpasses];
    Allpass apR_[kNumAllpasses];
};
