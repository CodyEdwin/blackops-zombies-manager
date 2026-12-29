/*
 * log.cpp - Lightweight file logger for the injected mod menu DLL.
 */
#include "log.hpp"

#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <cwchar>
#include <mutex>
#include <vector>

namespace zm_log {

namespace {

std::mutex g_mutex;
FILE *g_file = nullptr;
bool g_opened = false;
std::wstring g_path;

std::wstring resolve_path()
{
    wchar_t buffer[2048];
    DWORD len = GetEnvironmentVariableW(L"ZOMBIES_MANAGER_LOG", buffer,
                                        (DWORD)(sizeof(buffer) / sizeof(buffer[0])));
    if (len > 0 && len < sizeof(buffer) / sizeof(buffer[0])) {
        return std::wstring(buffer, len);
    }
    wchar_t temp[MAX_PATH + 1];
    DWORD temp_len = GetTempPathW(MAX_PATH, temp);
    if (temp_len > 0 && temp_len < MAX_PATH) {
        return std::wstring(temp, temp_len) + L"zombies_modmenu.log";
    }
    return L"zombies_modmenu.log";
}

std::string narrow_path(const std::wstring &wide)
{
    if (wide.empty()) {
        return std::string();
    }
    int need = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), (int)wide.size(),
                                   nullptr, 0, nullptr, nullptr);
    if (need <= 0) {
        return std::string();
    }
    std::string out((size_t)need, '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), (int)wide.size(), &out[0], need,
                        nullptr, nullptr);
    return out;
}

void ensure_open_locked()
{
    if (g_opened) {
        return;
    }
    g_opened = true;
    g_path = resolve_path();
    /* Plain byte stream: log lines are ASCII/UTF-8 already, and this avoids
     * MinGW/Wine wide-stream codec quirks that produce BOMs or mojibake. */
    g_file = _wfopen(g_path.c_str(), L"a");
    if (g_file == nullptr) {
        g_file = nullptr; /* debug output fallback in write() */
    }
}

} /* namespace */

void write(const char *level, const char *fmt, ...)
{
    char message[2048];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(message, sizeof(message), fmt, ap);
    va_end(ap);

    char line[2304];
    SYSTEMTIME st;
    GetLocalTime(&st);
    /* Milliseconds included so timing-sensitive features (triggerbot bursts,
     * aimbot) can be verified straight from the log. */
    snprintf(line, sizeof(line), "[%04d-%02d-%02d %02d:%02d:%02d.%03d] [%s] %s",
             st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond,
             (int)st.wMilliseconds, level != nullptr ? level : "INFO", message);

    std::lock_guard<std::mutex> lock(g_mutex);
    ensure_open_locked();
    if (g_file != nullptr) {
        fprintf(g_file, "%s\n", line);
        fflush(g_file);
    }
    /* OutputDebugString is useful when running under winedbg or reading Wine
     * debug logs; harmless otherwise. */
    OutputDebugStringA(line);
    OutputDebugStringA("\n");
}

std::string path()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_path.empty()) {
        g_path = resolve_path();
    }
    return narrow_path(g_path);
}

} /* namespace zm_log */
