/*
 * injector/injection.h - Remote LoadLibrary injection with verification.
 */
#ifndef INJ_INJECTION_H
#define INJ_INJECTION_H

#include <windows.h>

/* Exit codes returned by the injector helper and by inj_inject_dll(). */
enum {
    INJ_EXIT_OK             = 0,
    INJ_EXIT_BAD_ARGS       = 1,
    INJ_EXIT_NO_PROCESS     = 2,
    INJ_EXIT_OPEN_FAILED    = 3,
    INJ_EXIT_ALLOC_FAILED   = 4,
    INJ_EXIT_THREAD_FAILED  = 4,
    INJ_EXIT_DLL_NOT_FOUND  = 6,
    INJ_EXIT_LOAD_FAILED    = 5,
    INJ_EXIT_VERIFY_FAILED  = 5
};

/* Inject dll_path (a Windows/Wine path such as Z:\...\zombies_modmenu.dll)
 * into pid via VirtualAllocEx + WriteProcessMemory + CreateRemoteThread.
 * Returns INJ_EXIT_OK on success or an INJ_EXIT_* code. */
int inj_inject_dll(DWORD pid, const wchar_t *dll_path);

#endif /* INJ_INJECTION_H */
