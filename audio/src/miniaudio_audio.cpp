#include "miniaudio_audio.h"

#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <string>

#include "miniaudio.h"

namespace {

// 共用疊加式測試分軌（0 = base 底層、1 = mid 中層、2 = high 高層）
constexpr int kLayers = 3;
constexpr const char* kLayerFiles[kLayers] = {"base.flac", "mid.flac", "high.flac"};
// 從專案根目錄或 audio/ 目錄執行都找得到
constexpr const char* kAssetDirs[] = {"audio/assets/red_bean/", "assets/red_bean/"};

constexpr ma_uint32 kChunkFrames = 512;

float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

float coefFor(float tau, float sampleRate) {
    if (!(tau > 1e-4f)) return 1.0f;
    return 1.0f - std::exp(-1.0f / (tau * sampleRate));
}

// 從單一 decoder 讀取 frames 個立體聲畫格；到結尾自動回到開頭循環播放
void readLooping(ma_decoder* dec, float* out, ma_uint32 frames, ma_uint32 channels) {
    ma_uint64 totalRead = 0;
    bool looped = false;
    while (totalRead < frames) {
        ma_uint64 framesRead = 0;
        float* dst = out + totalRead * channels;
        ma_decoder_read_pcm_frames(dec, dst, frames - totalRead, &framesRead);
        totalRead += framesRead;
        if (totalRead < frames) {
            if ((framesRead == 0 && looped) || ma_decoder_seek_to_pcm_frame(dec, 0) != MA_SUCCESS) {
                std::memset(out + totalRead * channels, 0,
                            static_cast<std::size_t>(frames - totalRead) * channels * sizeof(float));
                break;
            }
            looped = true;
        }
    }
}

}  // namespace

struct MiniaudioAudio::Impl {
    explicit Impl(MixerTuning t) : tuning(t), activeTuning(t) {}

    static constexpr float kSampleRate = 48000.0f;
    static constexpr ma_uint32 kChannels = 2;

    ma_device device{};
    bool deviceReady = false;

    ma_decoder decoders[kLayers]{};
    bool stemsReady = false;

    // 控制端 → 音訊執行緒
    std::atomic<float> density{0.5f};
    std::atomic<bool> muted{false};

    // 調整平滑常數與總音量用：以鎖保護，音訊執行緒用 try_lock 取用，拿不到就沿用現有的
    std::mutex tuningMutex;
    MixerTuning tuning;
    bool tuningDirty = false;

    // 只由音訊執行緒存取
    MixerTuning activeTuning;
    float curDensity = 0.5f;
    float muteGain = 0.0f;   // 從靜音淡入，啟動時不會突然爆一聲
};

static void dataCallback(ma_device* device, void* output, const void*, ma_uint32 frames) {
    auto* impl = static_cast<MiniaudioAudio::Impl*>(device->pUserData);
    auto* out = static_cast<float*>(output);

    {
        std::unique_lock<std::mutex> lock(impl->tuningMutex, std::try_to_lock);
        if (lock.owns_lock() && impl->tuningDirty) {
            impl->activeTuning = impl->tuning;
            impl->tuningDirty = false;
        }
    }

    if (!impl->stemsReady) {
        std::memset(out, 0, static_cast<std::size_t>(frames) * MiniaudioAudio::Impl::kChannels * sizeof(float));
        return;
    }

    const float targetDensity = impl->density.load(std::memory_order_relaxed);
    const bool muted = impl->muted.load(std::memory_order_relaxed);
    const float aDen = coefFor(impl->activeTuning.densityTau, MiniaudioAudio::Impl::kSampleRate);
    const float aMute = coefFor(impl->activeTuning.muteTau, MiniaudioAudio::Impl::kSampleRate);
    const float master = clampf(impl->activeTuning.master, 0.0f, 1.0f);

    float layerBuf[kLayers][kChunkFrames * MiniaudioAudio::Impl::kChannels];
    ma_uint32 done = 0;
    while (done < frames) {
        const ma_uint32 n = (frames - done) < kChunkFrames ? (frames - done) : kChunkFrames;
        for (int k = 0; k < kLayers; ++k)
            readLooping(&impl->decoders[k], layerBuf[k], n, MiniaudioAudio::Impl::kChannels);

        float* dst = out + done * MiniaudioAudio::Impl::kChannels;
        for (ma_uint32 i = 0; i < n; ++i) {
            impl->curDensity += (targetDensity - impl->curDensity) * aDen;
            impl->muteGain += ((muted ? 0.0f : 1.0f) - impl->muteGain) * aMute;

            // 疊加式混音：base 常駐；density 0→0.5 淡入 mid；0.5→1 淡入 high
            const float d = impl->curDensity;
            const float gMid = clampf(d * 2.0f, 0.0f, 1.0f);
            const float gHigh = clampf((d - 0.5f) * 2.0f, 0.0f, 1.0f);
            const float g = master * impl->muteGain;

            const float l = layerBuf[0][2 * i] + layerBuf[1][2 * i] * gMid + layerBuf[2][2 * i] * gHigh;
            const float r = layerBuf[0][2 * i + 1] + layerBuf[1][2 * i + 1] * gMid + layerBuf[2][2 * i + 1] * gHigh;
            dst[2 * i] = clampf(l * g, -1.0f, 1.0f);
            dst[2 * i + 1] = clampf(r * g, -1.0f, 1.0f);
        }
        done += n;
    }
}

MiniaudioAudio::MiniaudioAudio(MixerTuning tuning) : impl_(new Impl(tuning)) {}

MiniaudioAudio::~MiniaudioAudio() {
    if (impl_ && impl_->deviceReady) ma_device_uninit(&impl_->device);   // 先停掉音訊執行緒，再釋放 decoder
    if (impl_ && impl_->stemsReady) {
        for (int k = 0; k < kLayers; ++k) ma_decoder_uninit(&impl_->decoders[k]);
    }
}

bool MiniaudioAudio::start(const char** errorMessage) {
    ma_decoder_config decCfg = ma_decoder_config_init(
        ma_format_f32, Impl::kChannels, static_cast<ma_uint32>(Impl::kSampleRate));
    for (const char* dir : kAssetDirs) {
        int opened = 0;
        for (int k = 0; k < kLayers; ++k) {
            const std::string path = std::string(dir) + kLayerFiles[k];
            if (ma_decoder_init_file(path.c_str(), &decCfg, &impl_->decoders[k]) != MA_SUCCESS) break;
            ++opened;
        }
        if (opened == kLayers) {
            impl_->stemsReady = true;
            break;
        }
        for (int k = 0; k < opened; ++k) ma_decoder_uninit(&impl_->decoders[k]);
    }

    ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
    cfg.playback.format = ma_format_f32;
    cfg.playback.channels = Impl::kChannels;
    cfg.sampleRate = static_cast<ma_uint32>(Impl::kSampleRate);
    cfg.dataCallback = dataCallback;
    cfg.pUserData = impl_.get();

    const ma_result r = ma_device_init(nullptr, &cfg, &impl_->device);
    if (r != MA_SUCCESS) {
        if (errorMessage) *errorMessage = ma_result_description(r);
        if (impl_->stemsReady) {
            for (int k = 0; k < kLayers; ++k) ma_decoder_uninit(&impl_->decoders[k]);
            impl_->stemsReady = false;
        }
        return false;
    }
    impl_->deviceReady = true;
    const ma_result s = ma_device_start(&impl_->device);
    if (s != MA_SUCCESS) {
        if (errorMessage) *errorMessage = ma_result_description(s);
        ma_device_uninit(&impl_->device);
        impl_->deviceReady = false;
        if (impl_->stemsReady) {
            for (int k = 0; k < kLayers; ++k) ma_decoder_uninit(&impl_->decoders[k]);
            impl_->stemsReady = false;
        }
        return false;
    }
    return true;
}

void MiniaudioAudio::update(float, const AudioState& state) {
    if (std::isfinite(state.density))
        impl_->density.store(clampf(state.density, 0.0f, 1.0f), std::memory_order_relaxed);
    impl_->muted.store(state.muted, std::memory_order_relaxed);
}

void MiniaudioAudio::setTuning(const MixerTuning& tuning) {
    std::lock_guard<std::mutex> lock(impl_->tuningMutex);
    impl_->tuning = tuning;
    impl_->tuningDirty = true;
}
