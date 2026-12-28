/*
 * dllmain.cpp - DLL entry point for zombies_modmenu.dll.
 *
 * DllMain must stay minimal: it only spawns a bootstrap worker thread (because
 * loading D3D9 / patching code inside DllMain would deadlock the loader lock).
 * The worker installs the IAT hook with retries, then stays alive to answer
 * Black Ops' modal startup dialogs ("Set Optimal Settings?", "Run In Safe
 * Mode?") with No. The first Present call initialises the ImGui overlay on
 * the render thread.
 */
#include <windows.h>
#include <cwchar>

#include "hooks.hpp"
#include "log.hpp"
#include "zm_actions.h"

/* Simple version export so the injector/manager can verify the DLL. */
extern "C" const char *ZmGetVersion(void)
{
    return ZM_VERSION;
}

namespace {

struct DialogSearch {
    HWND dialog;
};

BOOL CALLBACK find_blocking_dialog_cb(HWND hwnd, LPARAM lparam)
{
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(hwnd)) {
        return TRUE;
    }
    wchar_t title[256];
    if (GetWindowTextW(hwnd, title, (int)(sizeof(title) / sizeof(title[0]))) <= 0) {
        return TRUE;
    }
    if (wcsstr(title, L"Set Optimal Settings") != nullptr ||
        wcsstr(title, L"Run In Safe Mode") != nullptr) {
        reinterpret_cast<DialogSearch *>(lparam)->dialog = hwnd;
        return FALSE;
    }
    return TRUE;
}

BOOL CALLBACK find_no_button_cb(HWND child, LPARAM lparam)
{
    wchar_t cls[32];
    if (GetClassNameW(child, cls, (int)(sizeof(cls) / sizeof(cls[0]))) <= 0 ||
        _wcsicmp(cls, L"Button") != 0) {
        return TRUE;
    }
    wchar_t text[64];
    if (GetWindowTextW(child, text, (int)(sizeof(text) / sizeof(text[0]))) <= 0) {
        return TRUE;
    }
    const wchar_t *p = text;
    while (*p == L'&' || *p == L' ') {
        ++p;
    }
    if (_wcsicmp(p, L"No") == 0) {
        *reinterpret_cast<HWND *>(lparam) = child;
        return FALSE;
    }
    return TRUE;
}

/*
 * Black Ops shows modal Windows message boxes at startup:
 *   - "Set Optimal Settings?" when its CPU/GPU fingerprint changes (common
 *     under Wine where CPU timing is noisy);
 *   - "Run In Safe Mode?" after an unclean exit (the manager normally removes
 *     the crash marker, but this covers manual starts and races).
 * Unattended launches must answer No (keep existing settings / normal mode),
 * otherwise the game never reaches its D3D9 render loop and the overlay hooks
 * never fire. Runs on the bootstrap thread every 400 ms.
 */
void poll_blocking_dialogs()
{
    static HWND last_dialog = nullptr;
    if (last_dialog != nullptr && !IsWindow(last_dialog)) {
        last_dialog = nullptr;
    }
    DialogSearch search;
    search.dialog = nullptr;
    EnumWindows(find_blocking_dialog_cb, (LPARAM)&search);
    if (search.dialog == nullptr || search.dialog == last_dialog) {
        return;
    }
    HWND button = nullptr;
    EnumChildWindows(search.dialog, find_no_button_cb, (LPARAM)&button);
    if (button != nullptr) {
        wchar_t title[256];
        GetWindowTextW(search.dialog, title, (int)(sizeof(title) / sizeof(title[0])));
        PostMessageW(button, BM_CLICK, 0, 0);
        last_dialog = search.dialog;
        ZM_LOG_INFO("Auto-dismissed startup dialog \"%ls\" (clicked No)", title);
    }
}

DWORD WINAPI bootstrap_thread(LPVOID)
{
    ZM_LOG_INFO("zombies_modmenu bootstrap started (PID %lu)", (unsigned long)GetCurrentProcessId());
    for (int attempt = 1; attempt <= 40; ++attempt) {
        if (hooks::install()) {
            ZM_LOG_INFO("D3D9 hooks installed on attempt %d", attempt);
            /* Keep this thread alive as the startup-dialog watcher. */
            for (;;) {
                Sleep(400);
                poll_blocking_dialogs();
            }
        }
        ZM_LOG_WARN("Hook install attempt %d failed; retrying in 500 ms", attempt);
        Sleep(500);
    }
    ZM_LOG_ERROR("Could not install D3D9 hooks after 40 attempts");
    return 0;
}

} /* namespace */

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved)
{
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(instance);
        HANDLE thread = CreateThread(nullptr, 0, bootstrap_thread, nullptr, 0, nullptr);
        if (thread != nullptr) {
            CloseHandle(thread);
        } else {
            ZM_LOG_ERROR("CreateThread(bootstrap) failed: %lu", (unsigned long)GetLastError());
        }
    } else if (reason == DLL_PROCESS_DETACH) {
        if (reserved == nullptr) {
            hooks::uninstall();
        }
    }
    return TRUE;
}
