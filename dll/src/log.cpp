#include "log.h"

#include <windows.h>
#include <stdarg.h>
#include <stdio.h>

static CRITICAL_SECTION g_lock;
static HANDLE g_file = INVALID_HANDLE_VALUE;
static bool g_ready;

void LogOpen(const wchar_t* path)
{
    InitializeCriticalSection(&g_lock);
    g_file = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS,
                         FILE_ATTRIBUTE_NORMAL, nullptr);
    g_ready = true;
}

void Log(const char* fmt, ...)
{
    if (!g_ready) return;
    char line[1024];
    SYSTEMTIME t;
    GetLocalTime(&t);
    int n = _snprintf_s(line, sizeof line, _TRUNCATE, "%02d:%02d:%02d.%03d [%5lu] ",
                        t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, GetCurrentThreadId());
    if (n < 0) n = 0;
    va_list args;
    va_start(args, fmt);
    int m = _vsnprintf_s(line + n, sizeof line - n - 2, _TRUNCATE, fmt, args);
    va_end(args);
    n = m < 0 ? (int)strlen(line) : n + m;
    line[n++] = '\r';
    line[n++] = '\n';

    EnterCriticalSection(&g_lock);
    if (g_file != INVALID_HANDLE_VALUE)
    {
        DWORD written;
        WriteFile(g_file, line, (DWORD)n, &written, nullptr);
    }
    OutputDebugStringA(line);
    LeaveCriticalSection(&g_lock);
}
