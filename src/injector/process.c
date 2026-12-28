/*
 * injector/process.c - Process and module discovery helpers.
 */
#include "process.h"

#include <tlhelp32.h>
#include <wchar.h>
#include <string.h>

DWORD inj_find_process(const wchar_t *exe_name)
{
    if (exe_name == NULL || exe_name[0] == L'\0') {
        return 0;
    }
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) {
        return 0;
    }
    PROCESSENTRY32W pe;
    memset(&pe, 0, sizeof(pe));
    pe.dwSize = sizeof(pe);
    DWORD found = 0;
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, exe_name) == 0) {
                found = pe.th32ProcessID;
                break;
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return found;
}

DWORD inj_wait_for_process(const wchar_t *exe_name, int timeout_ms)
{
    DWORD pid = inj_find_process(exe_name);
    if (pid != 0) {
        return pid;
    }
    if (timeout_ms <= 0) {
        return 0;
    }
    /* Poll in small slices so a game that starts within 1-2 seconds is picked
     * up quickly without busy-waiting the CPU. */
    int waited = 0;
    while (waited < timeout_ms) {
        Sleep(200);
        waited += 200;
        pid = inj_find_process(exe_name);
        if (pid != 0) {
            return pid;
        }
    }
    return 0;
}

BYTE *inj_remote_module_base(DWORD pid, const wchar_t *module_name)
{
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
    if (snap == INVALID_HANDLE_VALUE) {
        return NULL;
    }
    MODULEENTRY32W me;
    memset(&me, 0, sizeof(me));
    me.dwSize = sizeof(me);
    BYTE *base = NULL;
    if (Module32FirstW(snap, &me)) {
        do {
            if (_wcsicmp(me.szModule, module_name) == 0) {
                base = me.modBaseAddr;
                break;
            }
        } while (Module32NextW(snap, &me));
    }
    CloseHandle(snap);
    return base;
}

typedef struct WindowSearch {
    DWORD pid;
    HWND  hwnd;
} WindowSearch;

static BOOL CALLBACK find_window_cb(HWND hwnd, LPARAM lparam)
{
    WindowSearch *search = (WindowSearch *)lparam;
    DWORD window_pid = 0;
    GetWindowThreadProcessId(hwnd, &window_pid);
    if (window_pid != search->pid || !IsWindowVisible(hwnd)) {
        return TRUE;
    }
    wchar_t title[256];
    if (GetWindowTextW(hwnd, title, (int)(sizeof(title) / sizeof(title[0]))) > 0) {
        search->hwnd = hwnd;
        return FALSE; /* stop enumeration */
    }
    return TRUE;
}

HWND inj_wait_for_window(DWORD pid, int timeout_ms)
{
    if (pid == 0) {
        return NULL;
    }
    int waited = 0;
    for (;;) {
        WindowSearch search;
        search.pid = pid;
        search.hwnd = NULL;
        EnumWindows(find_window_cb, (LPARAM)&search);
        if (search.hwnd != NULL) {
            return search.hwnd;
        }
        if (waited >= timeout_ms) {
            return NULL;
        }
        Sleep(200);
        waited += 200;
    }
}
