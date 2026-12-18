// 平台層的 Windows 實作（介面見 platform.h）。整個專案只有這個檔案會 include windows.h。
#define NOMINMAX
#include "platform/platform.h"

#include <windows.h>
#include <mmsystem.h>   // timeBeginPeriod / timeEndPeriod
#include <conio.h>

#include <ctime>
#include <cstring>

// ============================================================
//  ConsoleSession
// ============================================================

ConsoleSession::ConsoleSession() {
    SetConsoleOutputCP(CP_UTF8);
    out_ = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD outMode = 0;
    GetConsoleMode(out_, &outMode);
    SetConsoleMode(out_, outMode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);

    // 關閉「快速編輯模式」：否則滑鼠點一下會進入文字選取，輸出被擋住、動畫就暫停
    in_ = GetStdHandle(STD_INPUT_HANDLE);
    DWORD inMode = 0;
    GetConsoleMode(in_, &inMode);
    origInMode_ = static_cast<std::uint32_t>(inMode);
    SetConsoleMode(in_, (inMode & ~ENABLE_QUICK_EDIT_MODE) | ENABLE_EXTENDED_FLAGS);

    // 把系統計時器精度拉到 1ms：預設約 15.6ms，Sleep 會被湊整，影格間隔就會忽長忽短
    timeBeginPeriod(1);

    // 隱藏游標並清空螢幕
    write("\x1B[?25l\x1B[2J");
}

// 結束時恢復游標、顏色與主控台輸入模式
ConsoleSession::~ConsoleSession() {
    write("\x1B[0m\x1B[?25h\x1B[2J\x1B[H");
    SetConsoleMode(in_, static_cast<DWORD>(origInMode_));
    timeEndPeriod(1);
}

void ConsoleSession::write(const char* p, std::size_t n) {
    while (n > 0) {
        DWORD toWrite = static_cast<DWORD>(n > 32768 ? 32768 : n);
        DWORD written = 0;
        if (!WriteFile(out_, p, toWrite, &written, nullptr) || written == 0) break;
        p += written;
        n -= written;
    }
}

void ConsoleSession::write(const char* s) { write(s, std::strlen(s)); }

bool ConsoleSession::querySize(int& w, int& h) const {
    CONSOLE_SCREEN_BUFFER_INFO csbi{};
    if (!GetConsoleScreenBufferInfo(out_, &csbi)) return false;
    w = csbi.srWindow.Right - csbi.srWindow.Left + 1;
    h = csbi.srWindow.Bottom - csbi.srWindow.Top + 1;
    return true;
}

bool ConsoleSession::keyAvailable() const { return _kbhit() != 0; }

// 方向鍵等擴充鍵在 _getch 會分成兩次回傳：先 0 或 0xE0，再來才是實際鍵碼。
// 這裡一次讀完，方向鍵轉成 K_*，其他擴充鍵回傳 -1；否則第二個碼會被誤當成一般按鍵
// （例如 Delete 的 0x53 就是 'S'）。字母一律轉成大寫，場景與外殼只需要判斷大寫。
int ConsoleSession::readKey() const {
    const int ch = _getch();
    if (ch == 0 || ch == 0xE0) {
        switch (_getch()) {
        case 0x48: return K_UP;
        case 0x50: return K_DOWN;
        case 0x4B: return K_LEFT;
        case 0x4D: return K_RIGHT;
        default:   return -1;
        }
    }
    return (ch >= 'a' && ch <= 'z') ? ch - 'a' + 'A' : ch;
}

// ============================================================
//  FrameClock
// ============================================================

FrameClock::FrameClock(int fps, float maxDt) : maxDt_(maxDt) {
    LARGE_INTEGER freq;
    QueryPerformanceFrequency(&freq);
    freq_ = freq.QuadPart;
    frameTicks_ = freq_ / fps;
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    nextFrame_ = now.QuadPart + frameTicks_;
    prev_ = now.QuadPart;
}

float FrameClock::consumeDt() {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    float dt = static_cast<float>(now.QuadPart - prev_) / static_cast<float>(freq_);
    prev_ = now.QuadPart;
    return dt > maxDt_ ? maxDt_ : dt;
}

void FrameClock::waitNextFrame() {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    const LONGLONG remain = nextFrame_ - now.QuadPart;
    if (remain > 0) {
        Sleep(static_cast<DWORD>(remain * 1000 / freq_));
    } else {
        nextFrame_ = now.QuadPart; // 已經落後（例如視窗剛縮放），重新對齊，不連續補幀
    }
    nextFrame_ += frameTicks_;
}

// ============================================================
//  SystemSampler
// ============================================================

namespace {

ULONGLONG fileTimeToU64(const FILETIME& ft) {
    return (static_cast<ULONGLONG>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
}

int ramUsagePercent() {
    MEMORYSTATUSEX ms{};
    ms.dwLength = sizeof(ms);
    if (!GlobalMemoryStatusEx(&ms)) return 0;
    return static_cast<int>(ms.dwMemoryLoad); // 系統直接給 0~100
}

} // namespace

SystemSampler::SystemSampler(unsigned intervalMs) : intervalMs_(intervalMs) {
    updateCpu(); // 先建立基準值
    ramPercent_ = ramUsagePercent();
    lastSampleMs_ = GetTickCount64();
}

// CPU 使用率要看「兩次取樣之間」的差值，所以需要記住上一次的數值
void SystemSampler::updateCpu() {
    FILETIME idle, kernel, user;
    if (!GetSystemTimes(&idle, &kernel, &user)) return;
    const ULONGLONG i = fileTimeToU64(idle);
    const ULONGLONG total = fileTimeToU64(kernel) + fileTimeToU64(user); // kernel 已包含 idle
    if (prevTotal_ != 0) {
        const ULONGLONG dTotal = total - prevTotal_;
        const ULONGLONG dIdle = i - prevIdle_;
        if (dTotal > 0) cpuPercent_ = static_cast<int>((dTotal - dIdle) * 100 / dTotal);
    }
    prevIdle_ = i;
    prevTotal_ = total;
}

SysInfo SystemSampler::sample() {
    const ULONGLONG nowTick = GetTickCount64();
    if (nowTick - lastSampleMs_ >= intervalMs_) {
        updateCpu();
        ramPercent_ = ramUsagePercent();
        lastSampleMs_ = nowTick;
    }

    SysInfo info;
    info.cpuPercent = cpuPercent_;
    info.ramPercent = ramPercent_;

    std::time_t t = std::time(nullptr);
    std::tm nowTm{};
    localtime_s(&nowTm, &t); // 執行緒安全版本，不用處理回傳指標
    info.year   = nowTm.tm_year + 1900;
    info.month  = nowTm.tm_mon + 1;
    info.day    = nowTm.tm_mday;
    info.hour   = nowTm.tm_hour;
    info.minute = nowTm.tm_min;
    info.second = nowTm.tm_sec;
    return info;
}
