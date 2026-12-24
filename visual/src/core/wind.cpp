// 風的實作與參數。
#include "core/wind.h"

#include <algorithm>
#include <cmath>

#include "core/types.h"

namespace {

// ---- 可調參數 ----
constexpr float WIND_SPEED_MPS = 1.1f;              // 側風風速（公尺／秒），按 ← → 時的風力大小
constexpr float WIND_EASE_SECONDS = 0.8f;           // 風向追上目標值的時間常數（越大轉向越慢）

// 陣風：有風時不定時短暫增強，快起慢落。平常的風偏慢、陣風明顯較強，靠反差才看得出來。
// 上限受限於 15 FPS：雪的近層在最強時每幀約移動 2.5 格，再大會看成跳格
constexpr float GUST_INTERVAL_MIN_SECONDS = 8.0f;   // 起風後到第一陣、以及上一陣結束到下一陣的間隔
constexpr float GUST_INTERVAL_MAX_SECONDS = 20.0f;
constexpr float GUST_RISE_SECONDS = 1.0f;           // 增強到峰值的時間
constexpr float GUST_FALL_MIN_SECONDS = 3.0f;       // 從峰值退回平常風力的時間
constexpr float GUST_FALL_MAX_SECONDS = 5.0f;
constexpr float GUST_PEAK_MIN = 1.0f;               // 峰值多加的風力比例（1.0 = 平常的 2 倍）
constexpr float GUST_PEAK_MAX = 1.6f;
// 主動觸發（風已經吹向某一邊時再按同方向）的限制，連按或按住才不會一直吹
constexpr float GUST_KEY_REST_SECONDS = 3.0f;       // 一陣結束後，隔這麼久才能再觸發
constexpr float GUST_KEY_MIN_WIND = 0.9f;           // 風力要先到平常的這個比例（起風後約 2 秒）才能觸發

// 0 → 1 的平滑曲線，兩端斜率為 0，風力不會有折角
float smoothstep(float t) {
    t = std::min(1.0f, std::max(0.0f, t));
    return t * t * (3.0f - 2.0f * t);
}

} // namespace

float Wind::speedMps(float gustScale) const {
    return cur * WIND_SPEED_MPS * (1.0f + gust * gustScale);
}

void Wind::step(float dt) {
    cur += (static_cast<float>(dir) - cur) * (1.0f - std::exp(-dt / WIND_EASE_SECONDS));
    stepGust(dt);
}

// 以經過的秒數推進，不是每幀抽籤，所以頻率與形狀都和幀率無關
void Wind::stepGust(float dt) {
    rest_ = std::max(0.0f, rest_ - dt);
    if (blowing_) {
        gustTime_ += dt;
    } else if (dir == 0) {
        waiting_ = false;                       // 無風：取消倒數，下次起風重新算
        return;
    } else {
        if (!waiting_) {
            waiting_ = true;
            wait_ = randRange(GUST_INTERVAL_MIN_SECONDS, GUST_INTERVAL_MAX_SECONDS);
        }
        wait_ -= dt;
        if (wait_ > 0.0f) return;
        startGust(-wait_);                      // 超過的零頭算進這一陣
    }

    if (gustTime_ < GUST_RISE_SECONDS) {
        gust = gustPeak_ * smoothstep(gustTime_ / GUST_RISE_SECONDS);
    } else if (gustTime_ < GUST_RISE_SECONDS + gustFall_) {
        gust = gustPeak_ * (1.0f - smoothstep((gustTime_ - GUST_RISE_SECONDS) / gustFall_));
    } else {
        gust = 0.0f;
        blowing_ = false;
        rest_ = GUST_KEY_REST_SECONDS;
    }
}

// 開始一陣。自然與主動觸發共用，強度與長度的範圍相同；下一陣自然陣風在這一陣結束後重新倒數
void Wind::startGust(float elapsed) {
    waiting_ = false;
    blowing_ = true;
    gustTime_ = elapsed;
    gustPeak_ = randRange(GUST_PEAK_MIN, GUST_PEAK_MAX);
    gustFall_ = randRange(GUST_FALL_MIN_SECONDS, GUST_FALL_MAX_SECONDS);
}

// 使用者要求一陣。正在吹、剛吹完、或風還沒吹穩時直接忽略，不疊加也不排隊
void Wind::requestGust() {
    if (blowing_ || rest_ > 0.0f || cur * static_cast<float>(dir) < GUST_KEY_MIN_WIND) return;
    startGust(0.0f);
}

void Wind::push(int d) {
    if (dir == d) requestGust();
    else dir += d;
}

// SplitMix32：種子相近（例如用時間）時，抽出的數也不相關
float Wind::randRange(float lo, float hi) {
    std::uint32_t z = (rng_ += 0x9E3779B9u);
    z = (z ^ (z >> 16)) * 0x85EBCA6Bu;
    z = (z ^ (z >> 13)) * 0xC2B2AE35u;
    z ^= z >> 16;
    return lo + (hi - lo) * (static_cast<float>(z >> 8) / 16777216.0f);
}

bool Wind::handleKey(int key) {
    switch (key) {
    case K_LEFT:  push(-1); return true;
    case K_RIGHT: push(1);  return true;
    default:      return false;
    }
}
