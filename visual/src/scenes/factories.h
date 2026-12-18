// 各場景的工廠函式，只給 scenes/ 內部使用；外部請用 scenes.h 的 makeAllScenes()。
// 新增場景的步驟見 docs/DESIGN.md §4。
#pragma once

#include <memory>

#include "core/scene.h"
#include "core/wind.h"

std::unique_ptr<Scene> makeMatrixScene();
std::unique_ptr<Scene> makeRainScene(Wind& wind);   // 風向由外殼持有，與 Snow 共用
std::unique_ptr<Scene> makeSnowScene(Wind& wind);
