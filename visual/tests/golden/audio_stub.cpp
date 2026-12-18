// 回歸測試專用：不連真正的音訊裝置，makeAudio() 永遠回傳 NullAudio（輸出也不會發出聲音）。
#include "audio.h"

std::unique_ptr<IAudio> makeAudio() { return std::make_unique<NullAudio>(); }
