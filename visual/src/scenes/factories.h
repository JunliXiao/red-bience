// 各場景的工廠函式，只給 scenes/ 內部使用；外部請用 scenes.h 的 makeAllScenes()。
// 新增場景的步驟見 docs/DESIGN.md §4。
#pragma once

#include <memory>

#include "core/density.h"
#include "core/scene.h"
#include "core/wind.h"

// 風向（Rain、Snow）與密度（三個場景）由外殼持有、共用；場景只讀取密度
std::unique_ptr<Scene> makeMatrixScene(const Density& density);
std::unique_ptr<Scene> makeRainScene(Wind& wind, const Density& density);
std::unique_ptr<Scene> makeSnowScene(Wind& wind, const Density& density);
