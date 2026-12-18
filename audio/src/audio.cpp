#include "audio.h"

std::unique_ptr<IAudio> makeAudio() {
    return std::make_unique<NullAudio>();
}
