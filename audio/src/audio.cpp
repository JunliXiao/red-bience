#include "audio.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "miniaudio_audio.h"

std::unique_ptr<IAudio> makeAudio() {
    // 環境變數 RED_BIENCE_AUDIO=off：強制不要聲音（無頭環境、測試、單純想安靜時）
    const char* env = std::getenv("RED_BIENCE_AUDIO");
    if (env && std::strcmp(env, "off") == 0) return std::make_unique<NullAudio>();

    auto audio = std::make_unique<MiniaudioAudio>();
    bool missingMusic = false;
    if (!audio->start(nullptr, &missingMusic)) {
        if (missingMusic)
            return std::make_unique<NullAudio>("沒有找到音樂，聲音已關閉。把 FLAC 放到 audio/assets/music.flac");
        return std::make_unique<NullAudio>();   // 沒有裝置或被占用：靜音繼續跑，畫面不受影響
    }
    return audio;
}
