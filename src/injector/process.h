/*
 * injector/process.h - Process discovery helpers for the injector helper.
 */
#ifndef INJ_PROCESS_H
#define INJ_PROCESS_H

#include <windows.h>

/* Return PID of the first process whose executable basename matches (case
 * insensitive), or 0 when not running. */
DWORD inj_find_process(const wchar_t *exe_name);

/* Poll until the process appears or timeout_ms elapses. Returns PID or 0. */
DWORD inj_wait_for_process(const wchar_t *exe_name, int timeout_ms);

/* Find base address of a module inside another process via Toolhelp32.
 * Returns NULL if not found. */
BYTE *inj_remote_module_base(DWORD pid, const wchar_t *module_name);

/* Wait until the given PID owns a visible top-level window with a title.
 * Returns the window handle, or NULL on timeout. */
HWND inj_wait_for_window(DWORD pid, int timeout_ms);

#endif /* INJ_PROCESS_H */
