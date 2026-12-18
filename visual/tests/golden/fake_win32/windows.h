#pragma once
#include <cstdint>
#include <ctime>
typedef void* HANDLE;
typedef uint32_t DWORD;
typedef uint64_t ULONGLONG;
typedef int64_t LONGLONG;
typedef unsigned UINT;
typedef int BOOL;
typedef uint16_t WORD;
typedef int16_t SHORT;
struct FILETIME { DWORD dwLowDateTime, dwHighDateTime; };
struct MEMORYSTATUSEX { DWORD dwLength; DWORD dwMemoryLoad; ULONGLONG a,b,c,d,e,f; };
struct COORD { SHORT X, Y; };
struct SMALL_RECT { SHORT Left, Top, Right, Bottom; };
struct CONSOLE_SCREEN_BUFFER_INFO { COORD dwSize, dwCursorPosition; WORD wAttributes; SMALL_RECT srWindow; COORD dwMaximumWindowSize; };
union LARGE_INTEGER { struct { DWORD LowPart; int32_t HighPart; }; LONGLONG QuadPart; };
#define STD_OUTPUT_HANDLE ((DWORD)-11)
#define STD_INPUT_HANDLE ((DWORD)-10)
#define CP_UTF8 65001
#define ENABLE_VIRTUAL_TERMINAL_PROCESSING 4
#define ENABLE_QUICK_EDIT_MODE 0x40
#define ENABLE_EXTENDED_FLAGS 0x80
BOOL SetConsoleOutputCP(UINT);
HANDLE GetStdHandle(DWORD);
BOOL GetConsoleMode(HANDLE, DWORD*);
BOOL SetConsoleMode(HANDLE, DWORD);
BOOL GetSystemTimes(FILETIME*, FILETIME*, FILETIME*);
BOOL GlobalMemoryStatusEx(MEMORYSTATUSEX*);
ULONGLONG GetTickCount64();
BOOL QueryPerformanceFrequency(LARGE_INTEGER*);
BOOL QueryPerformanceCounter(LARGE_INTEGER*);
void Sleep(DWORD);
BOOL WriteFile(HANDLE, const void*, DWORD, DWORD*, void*);
BOOL GetConsoleScreenBufferInfo(HANDLE, CONSOLE_SCREEN_BUFFER_INFO*);
int localtime_s(struct tm*, const time_t*);
