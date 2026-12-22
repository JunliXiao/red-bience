// 場景清單：外殼只透過這個函式取得所有場景。
#pragma once

#include <memory>
#include <vector>

#include "core/density.h"
#include "core/scene.h"
#include "core/wind.h"

// 依 A / S 切換的順序排列（第一個是啟動時的場景）。風與密度由外殼持有，場景共用同一份。
std::vector<std::unique_ptr<Scene>> makeAllScenes(Wind& wind, const Density& density);
