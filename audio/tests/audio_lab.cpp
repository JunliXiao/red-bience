// audio_lab：不用跑整支動畫，單獨試聽與調校單檔即時空間處理參數。
// 用法：audio_lab [--density f] [--master f] [--tau-density s] [--tau-mute s]
//                 [--cutoff Hz] [--lowgain f] [--width f] [--reverb f] [--room f] [--damp f]
//                 [--seconds N]
// 執行中輸入指令（一行一個，Enter 送出）：
//   d f | master f | mute | unmute | tau <density|mute> s
//   cutoff Hz | lowgain f | width f | reverb f | room f | damp f | show | q
//   d 為 0~1（0=遠景低通、0.5=原音、1=寬立體聲＋殘響）
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>

#include "miniaudio_audio.h"

static std::mutex gMutex;       // 保護 gState / gTuning
static AudioState gState;
static SpatialTuning gTuning;
static std::atomic<bool> gQuit{false};
static std::atomic<bool> gTuningChanged{false};

static void show() {
    std::lock_guard<std::mutex> lock(gMutex);
    std::printf("d=%.2f muted=%d master=%.2f | tau d=%.2f mute=%.2f\n",
                gState.density, gState.muted ? 1 : 0, gTuning.master,
                gTuning.densityTau, gTuning.muteTau);
    std::printf("  spatial: cutoff=%.0fHz lowgain=%.2f width=%.2f reverb=%.2f room=%.2f damp=%.2f\n",
                gTuning.lowCutoffHz, gTuning.lowGain, gTuning.highWidth,
                gTuning.highReverb, gTuning.reverbRoom, gTuning.reverbDamp);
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
    else if (cmd == "d" && (in >> v)) gState.density = static_cast<float>(v);
    else if (cmd == "master" && (in >> v)) { gTuning.master = static_cast<float>(v); gTuningChanged = true; }
    else if (cmd == "cutoff" && (in >> v)) { gTuning.lowCutoffHz = static_cast<float>(v); gTuningChanged = true; }
    else if (cmd == "lowgain" && (in >> v)) { gTuning.lowGain = static_cast<float>(v); gTuningChanged = true; }
    else if (cmd == "width" && (in >> v)) { gTuning.highWidth = static_cast<float>(v); gTuningChanged = true; }
    else if (cmd == "reverb" && (in >> v)) { gTuning.highReverb = static_cast<float>(v); gTuningChanged = true; }
    else if (cmd == "room" && (in >> v)) { gTuning.reverbRoom = static_cast<float>(v); gTuningChanged = true; }
    else if (cmd == "damp" && (in >> v)) { gTuning.reverbDamp = static_cast<float>(v); gTuningChanged = true; }
    else if (cmd == "tau") {
        std::string which;
        if (in >> which >> v) {
            const float f = static_cast<float>(v);
            if (which == "density") gTuning.densityTau = f;
            else if (which == "mute") gTuning.muteTau = f;
            else { std::printf("未知的 tau：%s\n", which.c_str()); return; }
            gTuningChanged = true;
        }
    } else { std::printf("看不懂：%s\n", line.c_str()); }
}

int main(int argc, char** argv) {
    float seconds = 0.0f;   // 0 = 一直跑，直到輸入 q
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&](float& out) { if (i + 1 < argc) out = static_cast<float>(std::atof(argv[++i])); };
        if (a == "--density") next(gState.density);
        else if (a == "--master") next(gTuning.master);
        else if (a == "--tau-density") next(gTuning.densityTau);
        else if (a == "--tau-mute") next(gTuning.muteTau);
        else if (a == "--cutoff") next(gTuning.lowCutoffHz);
        else if (a == "--lowgain") next(gTuning.lowGain);
        else if (a == "--width") next(gTuning.highWidth);
        else if (a == "--reverb") next(gTuning.highReverb);
        else if (a == "--room") next(gTuning.reverbRoom);
        else if (a == "--damp") next(gTuning.reverbDamp);
        else if (a == "--seconds") next(seconds);
        else { std::fprintf(stderr, "未知的參數：%s\n", a.c_str()); return 2; }
    }

    MiniaudioAudio audio(gTuning);
    const char* err = nullptr;
    if (!audio.start(&err)) {
        std::fprintf(stderr, "無法啟動音訊：%s\n", err ? err : "?");
        return 1;
    }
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
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        if (seconds > 0.0f && std::chrono::duration<float>(std::chrono::steady_clock::now() - t0).count() >= seconds) break;
    }
    return 0;
}
