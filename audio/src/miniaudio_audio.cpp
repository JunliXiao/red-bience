#include "miniaudio_audio.h"

#include <atomic>
#include <mutex>

#include "miniaudio.h"

struct MiniaudioAudio::Impl {
    explicit Impl(MixerTuning t) : mixer(kSampleRate, t), tuning(t) {}

    static constexpr float kSampleRate = 48000.0f;

    ma_device device{};
    bool deviceReady = false;
    AmbienceMixer mixer;   // 只由音訊執行緒存取（建構與 setTuning 的重建除外，見 callback）

    // 控制端 → 音訊執行緒
    std::atomic<std::size_t> scene{0};
    std::atomic<float> density{0.5f}, speed{0.5f}, wind{0.0f};
    std::atomic<bool> muted{false};

    // 調整平滑常數用：以鎖保護，音訊執行緒用 try_lock 取用，拿不到就沿用現有的
    std::mutex tuningMutex;
    MixerTuning tuning;
    bool tuningDirty = false;
};

static void dataCallback(ma_device* device, void* output, const void*, ma_uint32 frames) {
    auto* impl = static_cast<MiniaudioAudio::Impl*>(device->pUserData);

    {
        std::unique_lock<std::mutex> lock(impl->tuningMutex, std::try_to_lock);
        if (lock.owns_lock() && impl->tuningDirty) {
            impl->mixer.setTuning(impl->tuning);
            impl->tuningDirty = false;
        }
    }

    AudioState s;
    s.scene = impl->scene.load(std::memory_order_relaxed);
    s.density = impl->density.load(std::memory_order_relaxed);
    s.speed = impl->speed.load(std::memory_order_relaxed);
    s.wind = impl->wind.load(std::memory_order_relaxed);
    s.muted = impl->muted.load(std::memory_order_relaxed);
    impl->mixer.setTarget(s);
    impl->mixer.render(static_cast<float*>(output), static_cast<int>(frames));
}

MiniaudioAudio::MiniaudioAudio(MixerTuning tuning) : impl_(new Impl(tuning)) {}

MiniaudioAudio::~MiniaudioAudio() {
    if (impl_ && impl_->deviceReady) ma_device_uninit(&impl_->device);   // 會先停掉音訊執行緒
}

bool MiniaudioAudio::start(const char** errorMessage) {
    ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
    cfg.playback.format = ma_format_f32;
    cfg.playback.channels = 2;
    cfg.sampleRate = static_cast<ma_uint32>(Impl::kSampleRate);
    cfg.dataCallback = dataCallback;
    cfg.pUserData = impl_.get();

    const ma_result r = ma_device_init(nullptr, &cfg, &impl_->device);
    if (r != MA_SUCCESS) {
        if (errorMessage) *errorMessage = ma_result_description(r);
        return false;
    }
    impl_->deviceReady = true;
    const ma_result s = ma_device_start(&impl_->device);
    if (s != MA_SUCCESS) {
        if (errorMessage) *errorMessage = ma_result_description(s);
        ma_device_uninit(&impl_->device);
        impl_->deviceReady = false;
        return false;
    }
    return true;
}

void MiniaudioAudio::update(float, const AudioState& state) {
    impl_->scene.store(state.scene, std::memory_order_relaxed);
    impl_->density.store(state.density, std::memory_order_relaxed);
    impl_->speed.store(state.speed, std::memory_order_relaxed);
    impl_->wind.store(state.wind, std::memory_order_relaxed);
    impl_->muted.store(state.muted, std::memory_order_relaxed);
}

void MiniaudioAudio::setTuning(const MixerTuning& tuning) {
    std::lock_guard<std::mutex> lock(impl_->tuningMutex);
    impl_->tuning = tuning;
    impl_->tuningDirty = true;
}
