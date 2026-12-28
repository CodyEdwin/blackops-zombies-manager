/*
 * injector/injection.c - Remote LoadLibrary injection with verification.
 *
 * Steps (each logged):
 *   1. Canonicalize and verify the DLL path.
 *   2. OpenProcess with thread + VM rights.
 *   3. Resolve LoadLibraryW's address in the target (same module + offset).
 *   4. VirtualAllocEx path buffer, WriteProcessMemory UTF-16 path.
 *   5. CreateRemoteThread(LoadLibraryW), wait, read HMODULE result.
 *   6. Verify the module exists in the target via Toolhelp32.
 */
#include "injection.h"
#include "log.h"
#include "process.h"

#include <tlhelp32.h>
#include <wchar.h>
#include <string.h>

/* Resolving a remote thread entry address inherently converts between function
 * pointers and integer/object addresses (Win32 API contract). Silence the ISO
 * C pedantic diagnostic locally; the conversions are intentional and size-
 * checked by the platform ABI. */
#if defined(__GNUC__)
#pragma GCC diagnostic ignored "-Wpedantic"
#endif

/* Return the wide basename of a path (pointer into the string). */
static const wchar_t *base_name_w(const wchar_t *path)
{
    const wchar_t *last = path;
    for (const wchar_t *p = path; p != NULL && *p != L'\0'; ++p) {
        if (*p == L'\\' || *p == L'/') {
            last = p + 1;
        }
    }
    return last;
}

/* Locate LoadLibraryW at the same offset in the target process's copy of the
 * module that contains it (usually kernelbase.dll on modern Windows/Wine,
 * kernel32.dll on older ones). Falls back to the local address when module
 * lookup is unavailable, which is typical for Wine's shared system DLLs. */
static LPTHREAD_START_ROUTINE remote_load_library(DWORD pid)
{
    HMODULE local_kernel = GetModuleHandleW(L"kernel32.dll");
    if (local_kernel == NULL) {
        return NULL;
    }
    FARPROC local_proc = GetProcAddress(local_kernel, "LoadLibraryW");
    if (local_proc == NULL) {
        return NULL;
    }

    MEMORY_BASIC_INFORMATION mbi;
    memset(&mbi, 0, sizeof(mbi));
    if (VirtualQuery((LPCVOID)local_proc, &mbi, sizeof(mbi)) == 0 ||
        mbi.AllocationBase == NULL) {
        return (LPTHREAD_START_ROUTINE)local_proc;
    }

    HMODULE owner = (HMODULE)mbi.AllocationBase;
    wchar_t owner_path[1024];
    DWORD len = GetModuleFileNameW(owner, owner_path, (DWORD)(sizeof(owner_path) / sizeof(owner_path[0])));
    if (len == 0 || len >= sizeof(owner_path) / sizeof(owner_path[0])) {
        return (LPTHREAD_START_ROUTINE)local_proc;
    }
    const wchar_t *owner_name = base_name_w(owner_path);
    BYTE *remote_owner = inj_remote_module_base(pid, owner_name);
    if (remote_owner == NULL) {
        inj_log("Target module %ls not found; using local LoadLibraryW fallback", owner_name);
        return (LPTHREAD_START_ROUTINE)local_proc;
    }

    uintptr_t offset = (uintptr_t)((BYTE *)local_proc - (BYTE *)owner);
    LPTHREAD_START_ROUTINE remote = (LPTHREAD_START_ROUTINE)(remote_owner + offset);
    inj_log("LoadLibraryW: %ls local=%p remote=%p (offset 0x%lx)",
            owner_name, (void *)local_proc, (void *)remote, (unsigned long)offset);
    return remote;
}

static BOOL module_loaded_in_target(DWORD pid, HMODULE expected_base, const wchar_t *dll_name)
{
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
    if (snap == INVALID_HANDLE_VALUE) {
        return FALSE;
    }
    MODULEENTRY32W me;
    memset(&me, 0, sizeof(me));
    me.dwSize = sizeof(me);
    BOOL found = FALSE;
    if (Module32FirstW(snap, &me)) {
        do {
            if ((expected_base != NULL && me.modBaseAddr == (BYTE *)expected_base) ||
                _wcsicmp(me.szModule, dll_name) == 0) {
                inj_log("Verified module %ls at base %p in target PID %lu",
                        me.szModule, (void *)me.modBaseAddr, (unsigned long)pid);
                found = TRUE;
                break;
            }
        } while (Module32NextW(snap, &me));
    }
    CloseHandle(snap);
    return found;
}

int inj_inject_dll(DWORD pid, const wchar_t *dll_path)
{
    if (pid == 0 || dll_path == NULL || dll_path[0] == L'\0') {
        inj_log("inject: invalid arguments");
        return INJ_EXIT_BAD_ARGS;
    }

    wchar_t full_path[2048];
    DWORD full_len = GetFullPathNameW(dll_path, (DWORD)(sizeof(full_path) / sizeof(full_path[0])),
                                     full_path, NULL);
    if (full_len == 0 || full_len >= sizeof(full_path) / sizeof(full_path[0])) {
        wcsncpy(full_path, dll_path, sizeof(full_path) / sizeof(full_path[0]) - 1);
        full_path[sizeof(full_path) / sizeof(full_path[0]) - 1] = L'\0';
    }
    DWORD attrs = GetFileAttributesW(full_path);
    if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_DIRECTORY)) {
        inj_log("DLL not found: %ls (error %lu)", full_path, (unsigned long)GetLastError());
        return INJ_EXIT_DLL_NOT_FOUND;
    }
    inj_log("Injecting %ls into PID %lu", full_path, (unsigned long)pid);

    HANDLE process = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_VM_OPERATION |
                                     PROCESS_VM_WRITE | PROCESS_VM_READ |
                                     PROCESS_QUERY_INFORMATION,
                                 FALSE, pid);
    if (process == NULL) {
        inj_log("OpenProcess(%lu) failed: error %lu", (unsigned long)pid,
                (unsigned long)GetLastError());
        return INJ_EXIT_OPEN_FAILED;
    }

    LPTHREAD_START_ROUTINE load_library = remote_load_library(pid);
    if (load_library == NULL) {
        inj_log("Could not resolve remote LoadLibraryW");
        CloseHandle(process);
        return INJ_EXIT_THREAD_FAILED;
    }

    SIZE_T path_bytes = (wcslen(full_path) + 1) * sizeof(wchar_t);
    void *remote_mem = VirtualAllocEx(process, NULL, path_bytes, MEM_COMMIT | MEM_RESERVE,
                                      PAGE_READWRITE);
    if (remote_mem == NULL) {
        inj_log("VirtualAllocEx(%lu bytes) failed: error %lu",
                (unsigned long)path_bytes, (unsigned long)GetLastError());
        CloseHandle(process);
        return INJ_EXIT_ALLOC_FAILED;
    }

    SIZE_T written = 0;
    if (!WriteProcessMemory(process, remote_mem, full_path, path_bytes, &written) ||
        written != path_bytes) {
        inj_log("WriteProcessMemory failed: error %lu (wrote %lu of %lu)",
                (unsigned long)GetLastError(), (unsigned long)written,
                (unsigned long)path_bytes);
        VirtualFreeEx(process, remote_mem, 0, MEM_RELEASE);
        CloseHandle(process);
        return INJ_EXIT_ALLOC_FAILED;
    }

    DWORD thread_id = 0;
    HANDLE thread = CreateRemoteThread(process, NULL, 0, load_library, remote_mem, 0, &thread_id);
    if (thread == NULL) {
        inj_log("CreateRemoteThread failed: error %lu", (unsigned long)GetLastError());
        VirtualFreeEx(process, remote_mem, 0, MEM_RELEASE);
        CloseHandle(process);
        return INJ_EXIT_THREAD_FAILED;
    }

    inj_log("Remote thread %lu started; waiting for LoadLibraryW...", (unsigned long)thread_id);
    DWORD wait_result = WaitForSingleObject(thread, 15000);
    DWORD module_base = 0;
    if (wait_result == WAIT_TIMEOUT) {
        inj_log("Timed out waiting for remote LoadLibraryW");
    } else {
        GetExitCodeThread(thread, &module_base);
        inj_log("LoadLibraryW returned module base 0x%08lx", (unsigned long)module_base);
    }

    CloseHandle(thread);
    VirtualFreeEx(process, remote_mem, 0, MEM_RELEASE);
    CloseHandle(process);

    if (wait_result == WAIT_TIMEOUT) {
        return INJ_EXIT_THREAD_FAILED;
    }
    if (module_base == 0) {
        inj_log("Remote LoadLibraryW failed to load the DLL");
        return INJ_EXIT_LOAD_FAILED;
    }

    const wchar_t *dll_name = base_name_w(full_path);
    if (!module_loaded_in_target(pid, (HMODULE)(uintptr_t)module_base, dll_name)) {
        inj_log("DLL load returned 0x%08lx but module %ls was not found in the target yet",
                (unsigned long)module_base, dll_name);
        return INJ_EXIT_VERIFY_FAILED;
    }
    inj_log("Injection complete");
    return INJ_EXIT_OK;
}
