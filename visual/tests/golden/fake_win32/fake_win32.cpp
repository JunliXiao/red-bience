// 決定性的 Win32 假實作（只給回歸測試用，Linux / WSL / MSYS2 上編譯）。
// 時間只由 Sleep 推進、按鍵與視窗大小依「第幾幀」腳本化，所以同一份程式碼每次跑出來的輸出完全相同。
//   環境變數 KEYS  ="幀:鍵碼,幀:鍵碼,..."   例 "5:32,8:0xE0,8:0x4D"（方向鍵是 0xE0 加第二碼）
//   環境變數 SIZES ="幀:寬x高,..."           例 "0:80x24,20:100x30"
// 輸出寫到標準輸出；結束時在標準錯誤印出呼叫次數。
// 決定性的 Win32 假實作：時間只由 Sleep 推進，按鍵與視窗大小依「第幾幀」腳本化
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <map>
#include <vector>
#include <string>
#include <sstream>
#include <cstring>
static long long g_ticks = 1000000;       // QPC 計數（頻率 10^7）
static int g_kb = 0, g_sz = 0;
static std::deque<int> g_q;
static std::map<int, std::vector<int>> g_keys;   // 第 n 次 _kbhit → 要塞進佇列的鍵
struct Sz { int n, w, h; };
static std::vector<Sz> g_sizes;
static bool g_init = false;
static void init() {
    if (g_init) return; g_init = true;
    // KEYS="5:32,8:122" ；SIZES="0:80x24,20:100x30"
    if (const char* k = getenv("KEYS")) {
        std::stringstream ss(k); std::string tok;
        while (std::getline(ss, tok, ',')) { int n, c; if (sscanf(tok.c_str(), "%d:%i", &n, &c) == 2) g_keys[n].push_back(c); }
    }
    const char* s = getenv("SIZES");
    std::stringstream ss(s ? s : "0:80x24"); std::string tok;
    while (std::getline(ss, tok, ',')) { Sz z; if (sscanf(tok.c_str(), "%d:%dx%d", &z.n, &z.w, &z.h) == 3) g_sizes.push_back(z); }
}
extern "C" time_t time(time_t* t) { if (t) *t = 1000; return 1000; }
int localtime_s(struct tm* r, const time_t*) { *r = tm{}; r->tm_year = 126; r->tm_mon = 10; r->tm_mday = 26; r->tm_hour = 12; r->tm_min = 34; r->tm_sec = 56; return 0; }
BOOL SetConsoleOutputCP(UINT) { return 1; }
HANDLE GetStdHandle(DWORD d) { return (HANDLE)(uintptr_t)d; }
BOOL GetConsoleMode(HANDLE, DWORD* m) { *m = 0x1F7; return 1; }
BOOL SetConsoleMode(HANDLE, DWORD) { return 1; }
BOOL GetSystemTimes(FILETIME* i, FILETIME* k, FILETIME* u) {
    unsigned long long t = (g_ticks - 1000000) / 10000; // ms
    auto set = [](FILETIME* f, unsigned long long v){ f->dwLowDateTime = (DWORD)v; f->dwHighDateTime = (DWORD)(v >> 32); };
    set(i, 1000 + t * 3 + (t % 7)); set(k, 5000 + t * 5 + (t % 7)); set(u, 2000 + t * 2);
    return 1;
}
BOOL GlobalMemoryStatusEx(MEMORYSTATUSEX* m) { m->dwMemoryLoad = 37; return 1; }
ULONGLONG GetTickCount64() { return (g_ticks - 1000000) / 10000; }
BOOL QueryPerformanceFrequency(LARGE_INTEGER* f) { f->QuadPart = 10000000; return 1; }
BOOL QueryPerformanceCounter(LARGE_INTEGER* c) { c->QuadPart = g_ticks; return 1; }
void Sleep(DWORD ms) { g_ticks += (long long)ms * 10000; }
BOOL WriteFile(HANDLE, const void* p, DWORD n, DWORD* w, void*) { fwrite(p, 1, n, stdout); *w = n; return 1; }
BOOL GetConsoleScreenBufferInfo(HANDLE, CONSOLE_SCREEN_BUFFER_INFO* c) {
    init();
    int n = g_sz++;
    Sz cur = g_sizes[0];
    for (auto& z : g_sizes) if (z.n <= n) cur = z;
    c->srWindow = {0, 0, (SHORT)(cur.w - 1), (SHORT)(cur.h - 1)};
    return 1;
}
unsigned timeBeginPeriod(unsigned) { return 0; }
unsigned timeEndPeriod(unsigned) { return 0; }
int _kbhit() {
    init();
    int n = g_kb++;
    auto it = g_keys.find(n);
    if (it != g_keys.end()) for (int c : it->second) g_q.push_back(c);
    return !g_q.empty();
}
int _getch() { int c = g_q.front(); g_q.pop_front(); return c; }
static struct Report { ~Report() { fprintf(stderr, "[stub] _kbhit calls=%d, size queries=%d\n", g_kb, g_sz); } } g_report;
