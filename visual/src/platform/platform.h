// 平台層的介面：主控台輸入輸出、影格計時、系統讀數取樣（規則見 docs/DESIGN.md §1）。
// 與作業系統無關（不含任何平台型別）；目前的實作是 platform_win32.cpp（Windows）與 platform_posix.cpp（macOS）。
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "core/types.h"

// 主控台的啟動、還原與輸入輸出：UTF-8、ANSI 跳脫序列、關閉快速編輯、1ms 計時器精度、隱藏游標。
// 建構時設定好、解構時還原。
class ConsoleSession {
public:
    ConsoleSession();
    ~ConsoleSession();

    ConsoleSession(const ConsoleSession&) = delete;
    ConsoleSession& operator=(const ConsoleSession&) = delete;

    // 直接寫出（繞過 CRT 的緩衝）；單次上限 32KB，避免整幀重畫時單次寫入過大。空字串不會有任何系統呼叫。
    void write(const char* data, std::size_t n);
    void write(const char* s);            // 以 '\0' 結尾的字串
    void write(const std::string& s) { write(s.data(), s.size()); }

    // 目前可見視窗的大小（不是整個緩衝區）；查詢失敗時回傳 false，呼叫端沿用舊值
    bool querySize(int& w, int& h) const;

    // 非阻塞的鍵盤輸入（無需按 Enter）。readKey() 呼叫前請先確認 keyAvailable()。
    // 方向鍵轉成 K_*（見 core/types.h）、字母一律轉成大寫、其他擴充鍵回傳 -1（呼叫端應忽略）。
    bool keyAvailable() const;
    int  readKey() const;

private:
    void*         out_ = nullptr;     // 標準輸出的控制代碼（實作私有）
    void*         in_ = nullptr;      // 標準輸入的控制代碼（實作私有）
    std::uint32_t origInMode_ = 0;    // 結束時要還原的輸入模式
};

// 固定節奏的影格計時：記錄「下一幀應該開始的時間」，而不是每幀固定 Sleep
class FrameClock {
public:
    // fps：目標畫面更新率；maxDt：單幀時間上限（秒），避免視窗被卡住後模擬瞬間跳太遠
    FrameClock(int fps, float maxDt);

    // 距離上一次呼叫經過的秒數，套用 maxDt 上限
    float consumeDt();

    // 睡到下一幀的預定時間；這一幀花多久就少睡多久，節奏才會穩
    void waitNextFrame();

private:
    long long freq_ = 1;
    long long frameTicks_ = 0;
    long long nextFrame_ = 0;
    long long prev_ = 0;
    float     maxDt_ = 0.1f;
};

// 系統讀數的取樣：CPU / RAM 依固定間隔更新，時間每次取最新值。
class SystemSampler {
public:
    explicit SystemSampler(unsigned intervalMs);   // 建構時先取一次基準值（CPU 使用率要看兩次取樣之間的差）

    // 每幀呼叫。CPU / RAM 即使看板關閉也照常取樣（成本可忽略），
    // 這樣看板重新開啟時讀數是新的，而不是「關閉期間的平均值」。
    SysInfo sample();

private:
    void updateCpu();

    unsigned           intervalMs_;
    unsigned long long lastSampleMs_ = 0;
    unsigned long long prevIdle_ = 0;
    unsigned long long prevTotal_ = 0;
    int                cpuPercent_ = 0;
    int                ramPercent_ = 0;
};
