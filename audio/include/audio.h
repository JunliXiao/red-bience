// 環境音效模組對外的精簡介面。只有純資料與抽象類別，不含任何音訊 API（miniaudio 之類會藏在 audio/src/）。
// 這個模組不認識 visual/：外殼自己把場景狀態轉成 AudioState 再傳進來。
#pragma once

#include <cstddef>
#include <memory>

// 每幀交給音效模組的狀態快照。
// 目前只使用 density 與 muted；scene、speed、wind 保留供未來擴充，現階段不影響聲音。
struct AudioState {
    std::size_t scene = 0;   // 目前場景索引（保留，目前未使用）
    float density = 0.5f;    // 0 ~ 1，場景的疏密程度（控制遠近與空間感）
    float speed = 0.5f;      // 0 ~ 1，場景的快慢（保留，目前未使用）
    float wind = 0.0f;       // -1 ~ +1，風向比例（保留，目前未使用）
    bool  muted = false;
};

class IAudio {
public:
    virtual ~IAudio() = default;
    // 每幀呼叫一次：dt 為這一幀經過的秒數
    virtual void update(float dt, const AudioState& state) = 0;
    // 程式結束、終端機還原後要印給使用者的單行提示（例如找不到音樂檔）；沒有則回傳 nullptr
    virtual const char* exitHint() const { return nullptr; }
};

// 空音訊：什麼都不做。找不到音效裝置或音檔、或單純不想要聲音時用；畫面模組不需要知道差別。
class NullAudio final : public IAudio {
public:
    explicit NullAudio(const char* hint = nullptr) : hint_(hint) {}
    void update(float, const AudioState&) override {}
    const char* exitHint() const override { return hint_; }

private:
    const char* hint_ = nullptr;
};

// 建立目前可用的音訊實作；裝置開不起來或停用音效時退回 NullAudio，不可回傳 nullptr。
std::unique_ptr<IAudio> makeAudio();
