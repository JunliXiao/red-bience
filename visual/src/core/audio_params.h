// 外殼每幀交給音效模組的狀態快照（只有資料，不含任何音訊 API；規則見 docs/DESIGN.md §12）。
#pragma once

#include <cstddef>

#include "audio.h"
#include "core/scene.h"
#include "core/wind.h"

struct AudioParams {
    std::size_t scene = 0;        // 目前場景的索引（makeAllScenes() 的順序）
    float density = 0.5f;         // 0 ~ 1，見 SceneAmbience
    float speed = 0.5f;           // 0 ~ 1，見 SceneAmbience
    float wind = 0.0f;            // -1 ~ +1，目前實際的風向比例（Wind::cur）；Matrix 不受風影響，由音效端決定要不要用
    bool  muted = false;
};

inline AudioParams makeAudioParams(std::size_t sceneIdx, const Scene& scene, const Wind& wind, bool muted) {
    const SceneAmbience a = scene.ambience();
    AudioParams p;
    p.scene = sceneIdx;
    p.density = a.density;
    p.speed = a.speed;
    p.wind = wind.cur;
    p.muted = muted;
    return p;
}

// 轉成音效模組自己的快照（兩邊各自定義欄位，音效模組不認識 visual/）
inline AudioState toAudioState(const AudioParams& p) {
    AudioState s;
    s.scene = p.scene;
    s.density = p.density;
    s.speed = p.speed;
    s.wind = p.wind;
    s.muted = p.muted;
    return s;
}
