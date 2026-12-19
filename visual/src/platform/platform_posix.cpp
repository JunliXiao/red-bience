// 平台層的 POSIX 實作（macOS；介面見 platform.h）。
// 系統讀數（CPU / RAM）目前只實作 macOS，其他 POSIX 系統固定顯示 0。
#include "platform/platform.h"

#include <poll.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

#ifdef __APPLE__
#include <mach/mach.h>
#include <sys/sysctl.h>

// Carbon / CoreFoundation 的輸入法 API（不 include <Carbon/Carbon.h> 或 <CoreFoundation/CoreFoundation.h>，
// 因為它們會帶進 MacTypes.h 的舊式 struct Rect，與 core/types.h 的 Rect 撞名）
struct __TISInputSource;
using TISInputSourceRef = __TISInputSource*;
extern "C" {
unsigned char CFEqual(const void* cf1, const void* cf2);
void CFRelease(const void* cf);
TISInputSourceRef TISCopyCurrentKeyboardInputSource(void);
TISInputSourceRef TISCopyCurrentASCIICapableKeyboardInputSource(void);
std::int32_t TISSelectInputSource(TISInputSourceRef inputSource);
}
#endif

#include <cerrno>
#include <csignal>
#include <cstring>
#include <ctime>
#include <string>

// ============================================================
//  ConsoleSession
// ============================================================

namespace {

constexpr char RESTORE_SEQ[] = "\x1B[0m\x1B[?25h\x1B[2J\x1B[H";   // 恢復顏色與游標、清螢幕
constexpr int  ESC_TIMEOUT_MS = 30;   // 單獨的 Esc 和方向鍵序列開頭相同：這段時間內沒有後續位元組，就當成 Esc

termios     g_origTermios;
bool        g_haveTermios = false;
std::string g_input;                  // 已經讀進來、還沒被 readKey() 取走的位元組

#ifdef __APPLE__
// 啟動時切到英文輸入法（避開 macOS Terminal.app 在全螢幕重繪下開啟中文組字框可能當機的問題，
// 也讓按鍵直接有反應），結束時還原。只從 ConsoleSession 建構／解構呼叫，不放進訊號處理函式。
TISInputSourceRef g_origInputSource = nullptr;

void switchToAsciiInput() {
    TISInputSourceRef cur = TISCopyCurrentKeyboardInputSource();
    TISInputSourceRef ascii = TISCopyCurrentASCIICapableKeyboardInputSource();
    if (cur && ascii && !CFEqual(cur, ascii)) {
        if (TISSelectInputSource(ascii) == 0) {
            g_origInputSource = cur;
            cur = nullptr;
        }
    }
    if (cur) CFRelease(cur);
    if (ascii) CFRelease(ascii);
}

void restoreInputSource() {
    if (!g_origInputSource) return;
    TISSelectInputSource(g_origInputSource);
    CFRelease(g_origInputSource);
    g_origInputSource = nullptr;
}
#endif

// 被訊號終止時解構子不會執行，所以在這裡還原終端機（只用 async-signal-safe 的呼叫）
void restoreAndReraise(int sig) {
    if (g_haveTermios) tcsetattr(STDIN_FILENO, TCSANOW, &g_origTermios);
    const ssize_t ignored = ::write(STDOUT_FILENO, RESTORE_SEQ, sizeof(RESTORE_SEQ) - 1);
    (void)ignored;
    std::signal(sig, SIG_DFL);
    std::raise(sig);
}

// 最多等 timeoutMs 毫秒，把目前讀得到的位元組接到 g_input 後面
void fillInput(int timeoutMs) {
    pollfd pfd{};
    pfd.fd = STDIN_FILENO;
    pfd.events = POLLIN;
    if (poll(&pfd, 1, timeoutMs) <= 0) return;
    char buf[64];
    const ssize_t n = ::read(STDIN_FILENO, buf, sizeof(buf));
    if (n > 0) g_input.append(buf, static_cast<std::size_t>(n));
}

// 取出下一個位元組；緩衝區空了就等一下。沒有資料時回傳 -1。
int nextByte(int timeoutMs) {
    if (g_input.empty()) fillInput(timeoutMs);
    if (g_input.empty()) return -1;
    const int c = static_cast<unsigned char>(g_input[0]);
    g_input.erase(0, 1);
    return c;
}

} // namespace

ConsoleSession::ConsoleSession() {
    // 這三個成員只有 Windows 實作用得到（這裡的狀態放在上面的檔案層變數）；引用一下，避免 clang 的未使用警告
    (void)out_;
    (void)in_;
    (void)origInMode_;

    // 逐鍵讀取、不回顯。關掉 ISIG 讓 Ctrl+C 變成一般按鍵（碼 3），由主迴圈正常結束；
    // 關掉 ICRNL 讓 Enter 維持 '\r'（和 Windows 一致）。
    if (tcgetattr(STDIN_FILENO, &g_origTermios) == 0) {
        g_haveTermios = true;
        termios raw = g_origTermios;
        raw.c_lflag &= ~(ICANON | ECHO | ISIG | IEXTEN);
        raw.c_iflag &= ~(ICRNL | IXON);
        raw.c_cc[VMIN] = 0;
        raw.c_cc[VTIME] = 0;
        tcsetattr(STDIN_FILENO, TCSANOW, &raw);
    }

    std::signal(SIGINT, restoreAndReraise);
    std::signal(SIGTERM, restoreAndReraise);
    std::signal(SIGHUP, restoreAndReraise);
    std::signal(SIGQUIT, restoreAndReraise);

    // 隱藏游標並清空螢幕
    write("\x1B[?25l\x1B[2J");

#ifdef __APPLE__
    switchToAsciiInput();
#endif
}

ConsoleSession::~ConsoleSession() {
#ifdef __APPLE__
    restoreInputSource();
#endif
    write(RESTORE_SEQ);
    if (g_haveTermios) tcsetattr(STDIN_FILENO, TCSANOW, &g_origTermios);
}

void ConsoleSession::write(const char* p, std::size_t n) {
    while (n > 0) {
        const std::size_t chunk = n > 32768 ? 32768 : n;
        const ssize_t written = ::write(STDOUT_FILENO, p, chunk);
        if (written < 0 && errno == EINTR) continue;
        if (written <= 0) break;
        p += written;
        n -= static_cast<std::size_t>(written);
    }
}

void ConsoleSession::write(const char* s) { write(s, std::strlen(s)); }

bool ConsoleSession::querySize(int& w, int& h) const {
    winsize ws{};
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) != 0 || ws.ws_col == 0 || ws.ws_row == 0) return false;
    w = ws.ws_col;
    h = ws.ws_row;
    return true;
}

bool ConsoleSession::keyAvailable() const {
    if (g_input.empty()) fillInput(0);
    return !g_input.empty();
}

// 方向鍵是跳脫序列：ESC [ A 或 ESC O A（應用程式游標模式）。整個序列一次讀完；
// 其他序列（功能鍵、帶修飾鍵的方向鍵、Alt 組合鍵）回傳 -1，殘留的位元組才不會被當成一般按鍵。
int ConsoleSession::readKey() const {
    const int ch = nextByte(0);
    if (ch != 27) return (ch >= 'a' && ch <= 'z') ? ch - 'a' + 'A' : ch;

    const int intro = nextByte(ESC_TIMEOUT_MS);
    if (intro < 0) return 27;                       // 單獨的 Esc
    if (intro == 27) return 27;                     // 連按兩次 Esc
    if (intro != '[' && intro != 'O') return -1;    // Alt + 某鍵

    bool hasParams = false;
    int c = nextByte(ESC_TIMEOUT_MS);
    // CSI 序列以 0x40–0x7E 的位元組結束，之前的都是參數
    while (intro == '[' && c >= 0x20 && c < 0x40) {
        hasParams = true;
        c = nextByte(ESC_TIMEOUT_MS);
    }
    if (hasParams) return -1;
    switch (c) {
    case 'A': return K_UP;
    case 'B': return K_DOWN;
    case 'C': return K_RIGHT;
    case 'D': return K_LEFT;
    default:  return -1;
    }
}

// ============================================================
//  FrameClock
// ============================================================

namespace {

long long monotonicNanos() {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<long long>(ts.tv_sec) * 1000000000LL + ts.tv_nsec;
}

} // namespace

FrameClock::FrameClock(int fps, float maxDt) : maxDt_(maxDt) {
    freq_ = 1000000000LL;
    frameTicks_ = freq_ / fps;
    const long long now = monotonicNanos();
    nextFrame_ = now + frameTicks_;
    prev_ = now;
}

float FrameClock::consumeDt() {
    const long long now = monotonicNanos();
    const float dt = static_cast<float>(now - prev_) / static_cast<float>(freq_);
    prev_ = now;
    return dt > maxDt_ ? maxDt_ : dt;
}

void FrameClock::waitNextFrame() {
    const long long now = monotonicNanos();
    const long long remain = nextFrame_ - now;
    if (remain > 0) {
        timespec req{};
        req.tv_sec = static_cast<time_t>(remain / freq_);
        req.tv_nsec = static_cast<long>(remain % freq_);
        while (nanosleep(&req, &req) != 0 && errno == EINTR) {}
    } else {
        nextFrame_ = now; // 已經落後（例如視窗剛縮放），重新對齊，不連續補幀
    }
    nextFrame_ += frameTicks_;
}

// ============================================================
//  SystemSampler
// ============================================================

namespace {

// 讀不到時回傳 0
int ramUsagePercent() {
#ifdef __APPLE__
    std::uint64_t total = 0;
    std::size_t len = sizeof(total);
    if (sysctlbyname("hw.memsize", &total, &len, nullptr, 0) != 0 || total == 0) return 0;

    const mach_port_t host = mach_host_self();
    vm_size_t pageSize = 0;
    vm_statistics64_data_t vm{};
    mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
    if (host_page_size(host, &pageSize) != KERN_SUCCESS) return 0;
    if (host_statistics64(host, HOST_VM_INFO64, reinterpret_cast<host_info64_t>(&vm), &count) != KERN_SUCCESS) return 0;

    // 使用中 + 固定配置 + 壓縮器佔用（接近「活動監視器」的已使用記憶體）
    const std::uint64_t pages = static_cast<std::uint64_t>(vm.active_count) + vm.wire_count + vm.compressor_page_count;
    return static_cast<int>(pages * pageSize * 100 / total);
#else
    return 0;
#endif
}

long long monotonicMillis() { return monotonicNanos() / 1000000; }

} // namespace

SystemSampler::SystemSampler(unsigned intervalMs) : intervalMs_(intervalMs) {
    updateCpu(); // 先建立基準值
    ramPercent_ = ramUsagePercent();
    lastSampleMs_ = static_cast<unsigned long long>(monotonicMillis());
}

// CPU 使用率要看「兩次取樣之間」的差值，所以需要記住上一次的數值
void SystemSampler::updateCpu() {
#ifdef __APPLE__
    host_cpu_load_info_data_t load{};
    mach_msg_type_number_t count = HOST_CPU_LOAD_INFO_COUNT;
    if (host_statistics(mach_host_self(), HOST_CPU_LOAD_INFO,
                        reinterpret_cast<host_info_t>(&load), &count) != KERN_SUCCESS) return;
    const unsigned long long idle = load.cpu_ticks[CPU_STATE_IDLE];
    unsigned long long total = 0;
    for (int s = 0; s < CPU_STATE_MAX; ++s) total += load.cpu_ticks[s];
    // 核心的計數器是 32 位元，繞回時跳過這一次
    if (prevTotal_ != 0 && total > prevTotal_ && idle >= prevIdle_) {
        const unsigned long long dTotal = total - prevTotal_;
        const unsigned long long dIdle = idle - prevIdle_;
        if (dIdle <= dTotal) cpuPercent_ = static_cast<int>((dTotal - dIdle) * 100 / dTotal);
    }
    prevIdle_ = idle;
    prevTotal_ = total;
#endif
}

SysInfo SystemSampler::sample() {
    const unsigned long long nowMs = static_cast<unsigned long long>(monotonicMillis());
    if (nowMs - lastSampleMs_ >= intervalMs_) {
        updateCpu();
        ramPercent_ = ramUsagePercent();
        lastSampleMs_ = nowMs;
    }

    SysInfo info;
    info.cpuPercent = cpuPercent_;
    info.ramPercent = ramPercent_;

    std::time_t t = std::time(nullptr);
    std::tm nowTm{};
    localtime_r(&t, &nowTm); // 執行緒安全版本
    info.year   = nowTm.tm_year + 1900;
    info.month  = nowTm.tm_mon + 1;
    info.day    = nowTm.tm_mday;
    info.hour   = nowTm.tm_hour;
    info.minute = nowTm.tm_min;
    info.second = nowTm.tm_sec;
    return info;
}
