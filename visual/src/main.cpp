// main.cpp — 外殼：主迴圈、全域按鍵、場景切換。
// 整體設計（分層、一幀的流程、按鍵歸屬）見 docs/DESIGN.md；下面主迴圈的步驟編號對應 §2。
// 編譯：在專案根目錄執行 build.bat（Windows）或 bash build.sh（macOS）。

#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <memory>
#include <string>
#include <vector>

#include "audio.h"
#include "core/audio_params.h"
#include "core/density.h"
#include "core/info_panel.h"
#include "core/renderer.h"
#include "core/scene.h"
#include "core/types.h"
#include "core/wind.h"
#include "platform/platform.h"
#include "scenes/scenes.h"

// ============================================================
//  可調參數（外殼）。各場景與風的參數在它們自己的檔案開頭。
// ============================================================

// ---- 全域 ----
constexpr int   TARGET_FPS = 15;                    // 目標畫面更新率
constexpr float MAX_DT = 0.1f;                      // 單幀時間上限（秒），避免視窗被卡住後雨滴瞬間飛出去
constexpr unsigned SYSINFO_INTERVAL_MS = 1000;      // CPU / RAM 更新間隔

// ============================================================
//  啟動參數解析
// ============================================================

struct CliOptions {
    size_t sceneIdx = 0;
    int    densityLevel = DEFAULT_DENSITY_LEVEL;
    bool   muted = false;
    bool   hidePanel = false;
    bool   showHelp = false;
};

static std::string toLowerAscii(const char* s) {
    std::string out;
    for (; *s; ++s) out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(*s))));
    return out;
}

static bool parseScene(const char* arg, size_t& out) {
    const std::string v = toLowerAscii(arg);
    if (v == "0" || v == "matrix") { out = 0; return true; }
    if (v == "1" || v == "rain")   { out = 1; return true; }
    if (v == "2" || v == "snow")   { out = 2; return true; }
    return false;
}

static bool parseDensity(const char* arg, int& out) {
    const std::string v = toLowerAscii(arg);
    if (v == "0" || v == "low" || v == "sparse")  { out = 0; return true; }
    if (v == "1" || v == "mid" || v == "normal")  { out = 1; return true; }
    if (v == "2" || v == "high" || v == "heavy")  { out = 2; return true; }
    return false;
}

static void printUsage(FILE* stream, const char* prog) {
    std::fprintf(stream,
        "用法：%s [選項]\n"
        "選項：\n"
        "  --scene <matrix|rain|snow|0|1|2>   指定起始場景（預設：matrix）\n"
        "  --density <low|mid|high|0|1|2>     指定起始密度（預設：mid）\n"
        "  --mute                             啟動時靜音\n"
        "  --no-panel                         啟動時隱藏中央資訊看板\n"
        "  -h, --help                         顯示這份說明\n",
        prog ? prog : "red-bience");
}

static bool parseArgs(int argc, char** argv, CliOptions& opts) {
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "-h" || a == "--help") {
            opts.showHelp = true;
            return true;
        } else if (a == "--mute") {
            opts.muted = true;
        } else if (a == "--no-panel") {
            opts.hidePanel = true;
        } else if (a == "--scene") {
            if (i + 1 >= argc || !parseScene(argv[++i], opts.sceneIdx)) {
                std::fprintf(stderr, "無效的 --scene 參數（可用：matrix, rain, snow, 0, 1, 2）\n");
                return false;
            }
        } else if (a == "--density") {
            if (i + 1 >= argc || !parseDensity(argv[++i], opts.densityLevel)) {
                std::fprintf(stderr, "無效的 --density 參數（可用：low, mid, high, 0, 1, 2）\n");
                return false;
            }
        } else {
            std::fprintf(stderr, "未知的選項：%s\n", a.c_str());
            return false;
        }
    }
    return true;
}

// ============================================================
//  外殼：主迴圈
// ============================================================

int main(int argc, char** argv) {
    CliOptions opts;
    if (!parseArgs(argc, argv, opts)) {
        printUsage(stderr, argc > 0 ? argv[0] : nullptr);
        return 2;
    }
    if (opts.showHelp) {
        printUsage(stdout, argc > 0 ? argv[0] : nullptr);
        return 0;
    }

    const char* audioHint = nullptr;
    {
        ConsoleSession console;

        std::srand(static_cast<unsigned int>(std::time(nullptr)));

        Wind wind; // 風：Rain、Snow 共用，由外殼持有
        wind.seedGusts(static_cast<std::uint32_t>(std::time(nullptr)));
        Density density; // 密度：三個場景共用，由外殼持有（Z / X），切換場景時不會重置
        density.level = opts.densityLevel;
        bool muted = opts.muted; // 靜音（M 鍵）

        std::vector<std::unique_ptr<Scene>> scenes = makeAllScenes(wind, density);
        size_t sceneIdx = opts.sceneIdx < scenes.size() ? opts.sceneIdx : 0;

        std::unique_ptr<IAudio> audio = makeAudio(); // 環境音；失敗時是空實作，不影響畫面
        audioHint = audio->exitHint();

        Renderer renderer;
        InfoPanel panel;
        if (opts.hidePanel) panel.toggle();
        SystemSampler sampler(SYSINFO_INTERVAL_MS);
        FrameClock frameClock(TARGET_FPS, MAX_DT);

        int width = 0, height = 0;

        // 切換場景：新場景依目前視窗大小重新配置；索引對應的字與顏色都換了，所以整幀重畫
        auto switchTo = [&](size_t next) {
            if (next == sceneIdx) return;
            sceneIdx = next;
            scenes[sceneIdx]->resize(width, height);
            renderer.invalidate();
        };

        while (true) {
            // 1. 輸入
            if (console.keyAvailable()) {
                const int key = console.readKey();
                if (key == '\r') {                          // Enter：看板開關
                    panel.toggle();
                } else if (key == 'M') {                    // M：靜音開關
                    muted = !muted;
                } else if (density.handleKey(key)) {        // Z / X：密度減低 / 升高
                    // 只改共用的檔位；場景在下一次 update() 自己跟上
                } else if (key == 'A' || key == 'S') {      // A / S：上一個 / 下一個場景（循環）
                    const size_t n = scenes.size();
                    switchTo(key == 'A' ? (sceneIdx + n - 1) % n : (sceneIdx + 1) % n);
                } else if (key == 'Q' || key == 27 || key == 3) {
                    break;                                  // 按 Q、ESC 或 Ctrl+C 退出
                } else if (key >= 0) {                      // 其餘交給目前的場景
                    if (scenes[sceneIdx]->onKey(key)) renderer.invalidate();
                }
            }

            // 2. 視窗大小（變了就重新配置，支援即時縮放）
            int curW = width, curH = height;
            console.querySize(curW, curH);
            if (curW != width || curH != height) {
                width = curW;
                height = curH;
                console.write("\x1B[2J");
                renderer.resize(width, height);
                scenes[sceneIdx]->resize(width, height);
            }

            // 3. 組出這一幀：看板保留區 → 清空格子 → 場景繪製 → 看板疊上 → 場景補畫
            Scene& scene = *scenes[sceneIdx];
            const Rect reserved = panel.refresh(width, height, sampler.sample());
            Cell* grid = renderer.beginFrame();
            scene.draw(grid, width, height, reserved);
            panel.draw(grid, width, height);
            scene.drawOver(grid, width, height);

            // 4. 和上一幀比對並輸出
            console.write(renderer.present(scene.palette()));

            // 5. 推進模擬，然後睡到下一幀
            const float dt = frameClock.consumeDt();
            wind.step(dt);
            scene.update(dt);
            // 把場景狀態轉成音效模組的快照，交給它推進
            audio->update(dt, toAudioState(makeAudioParams(sceneIdx, scene, wind, muted)));
            frameClock.waitNextFrame();
        }
    }

    // 終端機還原後再印提示，才不會被動畫清掉
    if (audioHint) std::puts(audioHint);
    return 0;
}
