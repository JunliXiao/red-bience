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

constexpr const char* kMusicFiles[] = {"music.flac", "music.wav"};
constexpr ma_uint32 kChunkFrames = 512;

float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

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

// 從 decoder 讀取 frames 個立體聲畫格；到結尾自動回到開頭循環播放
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
    explicit Impl(SpatialTuning t) : tuning(t), spatial(kSampleRate, t) {}

    static constexpr float kSampleRate = 48000.0f;
    static constexpr ma_uint32 kChannels = 2;

    ma_device device{};
    bool deviceReady = false;

    ma_decoder decoder{};
    bool decoderReady = false;

    // 控制端 → 音訊執行緒
    std::atomic<float> density{0.5f};
    std::atomic<bool> muted{false};

    // 調整空間處理參數用：以鎖保護，音訊執行緒用 try_lock 取用
    std::mutex tuningMutex;
    SpatialTuning tuning;
    bool tuningDirty = false;

    // 只由音訊執行緒存取
    SpatialProcessor spatial;
};

static void dataCallback(ma_device* device, void* output, const void*, ma_uint32 frames) {
    auto* impl = static_cast<MiniaudioAudio::Impl*>(device->pUserData);
    auto* out = static_cast<float*>(output);

    {
        std::unique_lock<std::mutex> lock(impl->tuningMutex, std::try_to_lock);
        if (lock.owns_lock() && impl->tuningDirty) {
            impl->spatial.setTuning(impl->tuning);
            impl->tuningDirty = false;
        }
    }

    if (!impl->decoderReady) {
        std::memset(out, 0, static_cast<std::size_t>(frames) * MiniaudioAudio::Impl::kChannels * sizeof(float));
        return;
    }

    AudioState st;
    st.density = impl->density.load(std::memory_order_relaxed);
    st.muted = impl->muted.load(std::memory_order_relaxed);
    impl->spatial.setTarget(st);

    float chunkBuf[kChunkFrames * MiniaudioAudio::Impl::kChannels];
    ma_uint32 done = 0;
    while (done < frames) {
        const ma_uint32 n = (frames - done) < kChunkFrames ? (frames - done) : kChunkFrames;
        readLooping(&impl->decoder, chunkBuf, n, MiniaudioAudio::Impl::kChannels);
        float* dst = out + done * MiniaudioAudio::Impl::kChannels;
        impl->spatial.process(chunkBuf, dst, static_cast<int>(n));
        done += n;
    }
}

MiniaudioAudio::MiniaudioAudio(SpatialTuning tuning) : impl_(new Impl(tuning)) {}

MiniaudioAudio::~MiniaudioAudio() {
    if (impl_ && impl_->deviceReady) ma_device_uninit(&impl_->device);   // 先停掉音訊執行緒，再釋放 decoder
    if (impl_ && impl_->decoderReady) ma_decoder_uninit(&impl_->decoder);
}

bool MiniaudioAudio::start(const char** errorMessage, bool* missingMusic) {
    if (missingMusic) *missingMusic = false;

    ma_decoder_config decCfg = ma_decoder_config_init(
        ma_format_f32, Impl::kChannels, static_cast<ma_uint32>(Impl::kSampleRate));
    for (const auto& dir : candidateAssetDirs()) {
        for (const char* file : kMusicFiles) {
            const std::string path = (dir / file).u8string();
            if (ma_decoder_init_file(path.c_str(), &decCfg, &impl_->decoder) == MA_SUCCESS) {
                impl_->decoderReady = true;
                break;
            }
        }
        if (impl_->decoderReady) break;
    }

    // 找不到音樂檔（或解碼失敗）：不開啟播放裝置，讓上層退回 NullAudio
    if (!impl_->decoderReady) {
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
        ma_decoder_uninit(&impl_->decoder);
        impl_->decoderReady = false;
        return false;
    }
    impl_->deviceReady = true;
    const ma_result s = ma_device_start(&impl_->device);
    if (s != MA_SUCCESS) {
        if (errorMessage) *errorMessage = ma_result_description(s);
        ma_device_uninit(&impl_->device);
        impl_->deviceReady = false;
        ma_decoder_uninit(&impl_->decoder);
        impl_->decoderReady = false;
        return false;
    }
    return true;
}

void MiniaudioAudio::update(float, const AudioState& state) {
    if (std::isfinite(state.density))
        impl_->density.store(clampf(state.density, 0.0f, 1.0f), std::memory_order_relaxed);
    impl_->muted.store(state.muted, std::memory_order_relaxed);
}

void MiniaudioAudio::setTuning(const SpatialTuning& tuning) {
    std::lock_guard<std::mutex> lock(impl_->tuningMutex);
    impl_->tuning = tuning;
    impl_->tuningDirty = true;
}
