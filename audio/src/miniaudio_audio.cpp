#include "miniaudio_audio.h"

#include <atomic>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#elif defined(__linux__)
#include <unistd.h>
#endif

#include "miniaudio.h"

namespace {

constexpr int kMaxLayers = 3;
constexpr const char* kSingleFiles[] = {"music.flac", "music.wav"};
// 路線 A 三軌疊加（過渡期間保留作對照，路線 B 驗收通過後於步驟 3 移除）
constexpr const char* kStemFiles[kMaxLayers] = {"red_bean/base.flac", "red_bean/mid.flac", "red_bean/high.flac"};

constexpr ma_uint32 kChunkFrames = 512;

float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

float coefFor(float tau, float sampleRate) {
    if (!(tau > 1e-4f)) return 1.0f;
    return 1.0f - std::exp(-1.0f / (tau * sampleRate));
}

// 取得目前執行檔所在的資料夾；取不到時回傳空路徑
std::filesystem::path executableDir() {
    std::error_code ec;
#ifdef _WIN32
    std::wstring buf(32768, L'\0');
    const DWORD len = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    if (len == 0 || len >= buf.size()) return {};
    buf.resize(len);
    return std::filesystem::path(buf).parent_path();
#elif defined(__APPLE__)
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    if (size == 0) return {};
    std::string buf(size, '\0');
    if (_NSGetExecutablePath(buf.data(), &size) != 0) return {};
    const std::filesystem::path p = std::filesystem::weakly_canonical(std::filesystem::path(buf.c_str()), ec);
    return (ec ? std::filesystem::path(buf.c_str()) : p).parent_path();
#elif defined(__linux__)
    const std::filesystem::path p = std::filesystem::read_symlink("/proc/self/exe", ec);
    return ec ? std::filesystem::path{} : p.parent_path();
#else
    return {};
#endif
}

// 尋找順序：執行檔旁邊的 assets/ → 目前工作目錄下的 audio/assets/ → assets/
std::vector<std::filesystem::path> candidateAssetDirs() {
    std::vector<std::filesystem::path> dirs;
    const std::filesystem::path exe = executableDir();
    if (!exe.empty()) dirs.push_back(exe / "assets");
    dirs.emplace_back("audio/assets");
    dirs.emplace_back("assets");
    return dirs;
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
    explicit Impl(MixerTuning t)
        : tuning(t), activeTuning(t), spatial(kSampleRate, makeSpatialFromMixer(t)) {
        spatialTuning = makeSpatialFromMixer(t);
    }

    static SpatialTuning makeSpatialFromMixer(const MixerTuning& t) {
        SpatialTuning s;
        s.densityTau = t.densityTau;
        s.muteTau = t.muteTau;
        s.master = t.master;
        return s;
    }

    static constexpr float kSampleRate = 48000.0f;
    static constexpr ma_uint32 kChannels = 2;

    ma_device device{};
    bool deviceReady = false;

    ma_decoder decoders[kMaxLayers]{};
    int decoderCount = 0;   // 1 = 單檔 music.flac/wav（路線 B）；3 = 路線 A 三軌疊加

    // 控制端 → 音訊執行緒
    std::atomic<float> density{0.5f};
    std::atomic<bool> muted{false};

    // 調整平滑常數、總音量與空間處理參數用：以鎖保護，音訊執行緒用 try_lock 取用
    std::mutex tuningMutex;
    MixerTuning tuning;
    SpatialTuning spatialTuning;
    bool tuningDirty = false;
    bool spatialDirty = false;

    // 只由音訊執行緒存取
    MixerTuning activeTuning;
    SpatialProcessor spatial;
    float curDensity = 0.5f;
    float muteGain = 0.0f;   // 從靜音淡入，啟動時不會突然爆一聲
};

static void dataCallback(ma_device* device, void* output, const void*, ma_uint32 frames) {
    auto* impl = static_cast<MiniaudioAudio::Impl*>(device->pUserData);
    auto* out = static_cast<float*>(output);

    {
        std::unique_lock<std::mutex> lock(impl->tuningMutex, std::try_to_lock);
        if (lock.owns_lock()) {
            if (impl->tuningDirty) {
                impl->activeTuning = impl->tuning;
                impl->tuningDirty = false;
            }
            if (impl->spatialDirty) {
                impl->spatial.setTuning(impl->spatialTuning);
                impl->spatialDirty = false;
            }
        }
    }

    if (impl->decoderCount <= 0) {
        std::memset(out, 0, static_cast<std::size_t>(frames) * MiniaudioAudio::Impl::kChannels * sizeof(float));
        return;
    }

    const float targetDensity = impl->density.load(std::memory_order_relaxed);
    const bool muted = impl->muted.load(std::memory_order_relaxed);

    float layerBuf[kMaxLayers][kChunkFrames * MiniaudioAudio::Impl::kChannels];
    ma_uint32 done = 0;

    if (impl->decoderCount == 1) {
        // 路線 B：單檔即時空間處理（低通／音量／中側寬度／立體聲殘響）
        AudioState st;
        st.density = targetDensity;
        st.muted = muted;
        impl->spatial.setTarget(st);

        while (done < frames) {
            const ma_uint32 n = (frames - done) < kChunkFrames ? (frames - done) : kChunkFrames;
            readLooping(&impl->decoders[0], layerBuf[0], n, MiniaudioAudio::Impl::kChannels);
            float* dst = out + done * MiniaudioAudio::Impl::kChannels;
            impl->spatial.process(layerBuf[0], dst, static_cast<int>(n));
            done += n;
        }
        return;
    }

    // 路線 A：三軌疊加（過渡期對照用）
    const float aDen = coefFor(impl->activeTuning.densityTau, MiniaudioAudio::Impl::kSampleRate);
    const float aMute = coefFor(impl->activeTuning.muteTau, MiniaudioAudio::Impl::kSampleRate);
    const float master = clampf(impl->activeTuning.master, 0.0f, 1.0f);

    while (done < frames) {
        const ma_uint32 n = (frames - done) < kChunkFrames ? (frames - done) : kChunkFrames;
        for (int k = 0; k < impl->decoderCount; ++k)
            readLooping(&impl->decoders[k], layerBuf[k], n, MiniaudioAudio::Impl::kChannels);

        float* dst = out + done * MiniaudioAudio::Impl::kChannels;
        for (ma_uint32 i = 0; i < n; ++i) {
            impl->curDensity += (targetDensity - impl->curDensity) * aDen;
            impl->muteGain += ((muted ? 0.0f : 1.0f) - impl->muteGain) * aMute;
            const float g = master * impl->muteGain;

            const float d = impl->curDensity;
            const float gMid = clampf(d * 2.0f, 0.0f, 1.0f);
            const float gHigh = clampf((d - 0.5f) * 2.0f, 0.0f, 1.0f);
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
    if (impl_) {
        for (int k = 0; k < impl_->decoderCount; ++k) ma_decoder_uninit(&impl_->decoders[k]);
    }
}

bool MiniaudioAudio::start(const char** errorMessage, bool* missingMusic, bool preferStems) {
    if (missingMusic) *missingMusic = false;

    ma_decoder_config decCfg = ma_decoder_config_init(
        ma_format_f32, Impl::kChannels, static_cast<ma_uint32>(Impl::kSampleRate));
    const std::vector<std::filesystem::path> dirs = candidateAssetDirs();

    auto trySingle = [&]() {
        for (const auto& dir : dirs) {
            for (const char* file : kSingleFiles) {
                const std::string path = (dir / file).u8string();
                if (ma_decoder_init_file(path.c_str(), &decCfg, &impl_->decoders[0]) == MA_SUCCESS) {
                    impl_->decoderCount = 1;
                    return;
                }
            }
        }
    };

    auto tryStems = [&]() {
        for (const auto& dir : dirs) {
            int opened = 0;
            for (int k = 0; k < kMaxLayers; ++k) {
                const std::string path = (dir / kStemFiles[k]).u8string();
                if (ma_decoder_init_file(path.c_str(), &decCfg, &impl_->decoders[k]) != MA_SUCCESS) break;
                ++opened;
            }
            if (opened == kMaxLayers) {
                impl_->decoderCount = kMaxLayers;
                return;
            }
            for (int k = 0; k < opened; ++k) ma_decoder_uninit(&impl_->decoders[k]);
        }
    };

    if (preferStems) {
        tryStems();
        if (impl_->decoderCount == 0) trySingle();
    } else {
        trySingle();
        if (impl_->decoderCount == 0) tryStems();
    }

    // 找不到任何音樂檔（或解碼失敗）：不開啟播放裝置，讓上層退回 NullAudio
    if (impl_->decoderCount == 0) {
        if (missingMusic) *missingMusic = true;
        if (errorMessage) *errorMessage = "music file not found (audio/assets/music.flac)";
        return false;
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
        for (int k = 0; k < impl_->decoderCount; ++k) ma_decoder_uninit(&impl_->decoders[k]);
        impl_->decoderCount = 0;
        return false;
    }
    impl_->deviceReady = true;
    const ma_result s = ma_device_start(&impl_->device);
    if (s != MA_SUCCESS) {
        if (errorMessage) *errorMessage = ma_result_description(s);
        ma_device_uninit(&impl_->device);
        impl_->deviceReady = false;
        for (int k = 0; k < impl_->decoderCount; ++k) ma_decoder_uninit(&impl_->decoders[k]);
        impl_->decoderCount = 0;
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
    impl_->spatialTuning.densityTau = tuning.densityTau;
    impl_->spatialTuning.muteTau = tuning.muteTau;
    impl_->spatialTuning.master = tuning.master;
    impl_->spatialDirty = true;
}

void MiniaudioAudio::setSpatialTuning(const SpatialTuning& tuning) {
    std::lock_guard<std::mutex> lock(impl_->tuningMutex);
    impl_->spatialTuning = tuning;
    impl_->spatialDirty = true;
}

int MiniaudioAudio::activeLayers() const {
    return impl_ ? impl_->decoderCount : 0;
}
