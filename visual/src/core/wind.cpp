// 風的實作與參數。
#include "core/wind.h"

#include <algorithm>
#include <cmath>

#include "core/types.h"

namespace {

// ---- 可調參數 ----
constexpr float WIND_SPEED_MPS = 1.5f;              // 側風風速（公尺／秒），按 ← → 時的風力大小
constexpr float WIND_EASE_SECONDS = 0.8f;           // 風向追上目標值的時間常數（越大轉向越慢）

} // namespace

float Wind::speedMps() const {
    return cur * WIND_SPEED_MPS;
}

void Wind::step(float dt) {
    cur += (static_cast<float>(dir) - cur) * (1.0f - std::exp(-dt / WIND_EASE_SECONDS));
}

bool Wind::handleKey(int key) {
    switch (key) {
    case K_LEFT:  dir = std::max(-1, dir - 1); return true;
    case K_RIGHT: dir = std::min(1, dir + 1);  return true;
    default:      return false;
    }
}
