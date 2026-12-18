// 場景清單：外殼只透過這個函式取得所有場景。
#pragma once

#include <memory>
#include <vector>

#include "core/scene.h"
#include "core/wind.h"

// 依 A / S 切換的順序排列（第一個是啟動時的場景）。風由外殼持有，需要風的場景共用同一個。
std::vector<std::unique_ptr<Scene>> makeAllScenes(Wind& wind);
