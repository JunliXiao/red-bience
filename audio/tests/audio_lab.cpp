// audio_lab：不用跑整支動畫，單獨試聽與調校環境音。
// 用法：audio_lab [--density f] [--master f] [--tau-density s] [--tau-mute s]
//                 [--cutoff Hz] [--lowgain f] [--width f] [--reverb f] [--room f] [--damp f]
//                 [--stems] [--seconds N]
// 執行中輸入指令（一行一個，Enter 送出）：
//   d f | master f | mute | unmute | tau <density|mute> s
//   cutoff Hz | lowgain f | width f | reverb f | room f | damp f | show | q
//   d 為 0~1（0=遠景低通、0.5=原音、1=寬立體聲＋殘響）；--stems 可切回三軌疊加做 A/B 對照
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>

#include "miniaudio_audio.h"

static std::mutex gMutex;       // 保護 gState / gTuning / gSpatial
static AudioState gState;
static MixerTuning gTuning;
static SpatialTuning gSpatial;
static std::atomic<bool> gQuit{false};
static std::atomic<bool> gTuningChanged{false};
static std::atomic<bool> gSpatialChanged{false};
static int gModeLayers = 0;

static void show() {
    std::lock_guard<std::mutex> lock(gMutex);
    std::printf("[%s] d=%.2f muted=%d master=%.2f | tau d=%.2f mute=%.2f\n",
                gModeLayers == 1 ? "路線B 單檔即時DSP" : "路線A 三軌疊加",
                gState.density, gState.muted ? 1 : 0, gSpatial.master,
                gSpatial.densityTau, gSpatial.muteTau);
    if (gModeLayers == 1) {
        std::printf("  spatial: cutoff=%.0fHz lowgain=%.2f width=%.2f reverb=%.2f room=%.2f damp=%.2f\n",
                    gSpatial.lowCutoffHz, gSpatial.lowGain, gSpatial.highWidth,
                    gSpatial.highReverb, gSpatial.reverbRoom, gSpatial.reverbDamp);
    }
    std::fflush(stdout);
}

static void handle(const std::string& line) {
    std::istringstream in(line);
    std::string cmd;
    if (!(in >> cmd)) return;
    double v = 0.0;
    std::lock_guard<std::mutex> lock(gMutex);
    if (cmd == "q" || cmd == "quit") gQuit = true;
    else if (cmd == "mute") gState.muted = true;
    else if (cmd == "unmute") gState.muted = false;
    else if (cmd == "show") { /* 下面統一顯示 */ }
    else if (cmd == "scene" && (in >> v)) gState.scene = static_cast<std::size_t>(v < 0 ? 0 : v);
    else if (cmd == "d" && (in >> v)) gState.density = static_cast<float>(v);
    else if (cmd == "s" && (in >> v)) gState.speed = static_cast<float>(v);
    else if (cmd == "w" && (in >> v)) gState.wind = static_cast<float>(v);
    else if (cmd == "master" && (in >> v)) {
        gTuning.master = gSpatial.master = static_cast<float>(v);
        gTuningChanged = gSpatialChanged = true;
    } else if (cmd == "cutoff" && (in >> v)) { gSpatial.lowCutoffHz = static_cast<float>(v); gSpatialChanged = true; }
    else if (cmd == "lowgain" && (in >> v)) { gSpatial.lowGain = static_cast<float>(v); gSpatialChanged = true; }
    else if (cmd == "width" && (in >> v)) { gSpatial.highWidth = static_cast<float>(v); gSpatialChanged = true; }
    else if (cmd == "reverb" && (in >> v)) { gSpatial.highReverb = static_cast<float>(v); gSpatialChanged = true; }
    else if (cmd == "room" && (in >> v)) { gSpatial.reverbRoom = static_cast<float>(v); gSpatialChanged = true; }
    else if (cmd == "damp" && (in >> v)) { gSpatial.reverbDamp = static_cast<float>(v); gSpatialChanged = true; }
    else if (cmd == "tau") {
        std::string which;
        if (in >> which >> v) {
            const float f = static_cast<float>(v);
            if (which == "density") { gTuning.densityTau = gSpatial.densityTau = f; }
            else if (which == "speed") { gTuning.speedTau = f; }
            else if (which == "wind") { gTuning.windTau = f; }
            else if (which == "scene") { gTuning.sceneTau = f; }
            else if (which == "mute") { gTuning.muteTau = gSpatial.muteTau = f; }
            else { std::printf("未知的 tau：%s\n", which.c_str()); return; }
            gTuningChanged = gSpatialChanged = true;
        }
    } else { std::printf("看不懂：%s\n", line.c_str()); }
}

int main(int argc, char** argv) {
    float seconds = 0.0f;   // 0 = 一直跑，直到輸入 q
    bool preferStems = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&](float& out) { if (i + 1 < argc) out = static_cast<float>(std::atof(argv[++i])); };
        float f = 0.0f;
        if (a == "--stems") preferStems = true;
        else if (a == "--scene") { next(f); gState.scene = static_cast<std::size_t>(f < 0 ? 0 : f); }
        else if (a == "--density") next(gState.density);
        else if (a == "--speed") next(gState.speed);
        else if (a == "--wind") next(gState.wind);
        else if (a == "--master") { next(f); gTuning.master = gSpatial.master = f; }
        else if (a == "--tau-density") { next(f); gTuning.densityTau = gSpatial.densityTau = f; }
        else if (a == "--tau-speed") next(gTuning.speedTau);
        else if (a == "--tau-wind") next(gTuning.windTau);
        else if (a == "--tau-scene") next(gTuning.sceneTau);
        else if (a == "--tau-mute") { next(f); gTuning.muteTau = gSpatial.muteTau = f; }
        else if (a == "--cutoff") next(gSpatial.lowCutoffHz);
        else if (a == "--lowgain") next(gSpatial.lowGain);
        else if (a == "--width") next(gSpatial.highWidth);
        else if (a == "--reverb") next(gSpatial.highReverb);
        else if (a == "--room") next(gSpatial.reverbRoom);
        else if (a == "--damp") next(gSpatial.reverbDamp);
        else if (a == "--seconds") next(seconds);
        else { std::fprintf(stderr, "未知的參數：%s\n", a.c_str()); return 2; }
    }

    MiniaudioAudio audio(gTuning);
    audio.setSpatialTuning(gSpatial);
    const char* err = nullptr;
    if (!audio.start(&err, nullptr, preferStems)) {
        std::fprintf(stderr, "無法啟動音訊：%s\n", err ? err : "?");
        return 1;
    }
    gModeLayers = audio.activeLayers();
    audio.update(0.0f, gState);

    std::printf("audio_lab 已啟動。輸入 show 看目前狀態，q 離開。\n");
    show();

    std::thread input([] {
        std::string line;
        while (!gQuit && std::getline(std::cin, line)) {
            handle(line);
            if (line.rfind("show", 0) == 0 || line.empty()) show();
        }
    });
    input.detach();   // getline 會卡在輸入上；離開時直接結束行程

    const auto t0 = std::chrono::steady_clock::now();
    while (!gQuit) {
        {
            std::lock_guard<std::mutex> lock(gMutex);
            audio.update(0.02f, gState);
            if (gTuningChanged.exchange(false)) audio.setTuning(gTuning);
            if (gSpatialChanged.exchange(false)) audio.setSpatialTuning(gSpatial);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        if (seconds > 0.0f && std::chrono::duration<float>(std::chrono::steady_clock::now() - t0).count() >= seconds) break;
    }
    return 0;
}
