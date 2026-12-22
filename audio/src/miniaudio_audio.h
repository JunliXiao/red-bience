// 以 miniaudio 播放環境音的 IAudio 實作。miniaudio 的標頭不會漏到這裡（pimpl）。
// 執行緒：update() 在呼叫端執行緒，只寫入原子變數；混音在 miniaudio 的音訊執行緒，只讀它們。
#pragma once

#include <memory>

#include "ambience_mixer.h"
#include "audio.h"

class MiniaudioAudio final : public IAudio {
public:
    explicit MiniaudioAudio(MixerTuning tuning = {});
    ~MiniaudioAudio() override;
    MiniaudioAudio(const MiniaudioAudio&) = delete;
    MiniaudioAudio& operator=(const MiniaudioAudio&) = delete;

    // 初始化並啟動播放裝置；失敗（找不到音樂、沒有裝置、被占用等）回傳 false，errorMessage 放原因。
    // missingMusic != nullptr 時，若失敗原因是找不到音樂檔（或解碼失敗）會設為 true。
    bool start(const char** errorMessage = nullptr, bool* missingMusic = nullptr);

    void update(float dt, const AudioState& state) override;

    // 給 audio_lab 即時調整平滑常數與總音量（音訊執行緒下一個區塊生效）
    void setTuning(const MixerTuning& tuning);

    struct Impl;   // 實作細節（public 只是讓音訊 callback 這個自由函式能取用型別名稱）

private:
    std::unique_ptr<Impl> impl_;
};
