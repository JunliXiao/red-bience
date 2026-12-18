// 環境音效模組對外的精簡介面。只有純資料與抽象類別，不含任何音訊 API（miniaudio 之類會藏在 audio/src/）。
// 這個模組不認識 visual/：外殼自己把場景狀態轉成 AudioState 再傳進來。
#pragma once

#include <cstddef>
#include <memory>

// 每幀交給音效模組的狀態快照
struct AudioState {
    std::size_t scene = 0;   // 目前場景索引（對應哪一組環境音）
    float density = 0.5f;    // 0 ~ 1，場景的疏密程度
    float speed = 0.5f;      // 0 ~ 1，場景的快慢
    float wind = 0.0f;       // -1 ~ +1，風向比例（左右聲道平衡的依據）
    bool  muted = false;
};

class IAudio {
public:
    virtual ~IAudio() = default;
    // 每幀呼叫一次：dt 為這一幀經過的秒數
    virtual void update(float dt, const AudioState& state) = 0;
};

// 空音訊：什麼都不做。找不到音效裝置或音檔、或單純不想要聲音時用；畫面模組不需要知道差別。
class NullAudio final : public IAudio {
public:
    void update(float, const AudioState&) override {}
};

// 建立目前可用的音訊實作。現階段一律回傳 NullAudio；之後有 miniaudio 實作時，失敗也要退回 NullAudio，不可回傳 nullptr。
std::unique_ptr<IAudio> makeAudio();
