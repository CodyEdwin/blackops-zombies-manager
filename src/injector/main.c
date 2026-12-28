/*
 * injector/main.c - 32-bit Windows injector helper run under Wine.
 *
 * Usage:
 *   injector.exe --dll <path> [--process BlackOps.exe] [--wait 60] [--log <path>]
 *
 * Exit codes: 0 ok, 1 bad args, 2 process not found, 3 OpenProcess failed,
 *             4 alloc/write/thread failed, 5 load/verify failed, 6 DLL missing.
 */
#include <windows.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

#include "injection.h"
#include "log.h"
#include "process.h"

static void log_usage(void)
{
    printf("Usage: injector.exe --dll <path> [--process <name>] [--wait <seconds>] [--log <path>]\n");
}

int main(void)
{
    int argc = 0;
    LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv == NULL) {
        fprintf(stderr, "injector: CommandLineToArgvW failed (%lu)\n",
                (unsigned long)GetLastError());
        return INJ_EXIT_BAD_ARGS;
    }

    const wchar_t *dll_path = NULL;
    const wchar_t *process_name = L"BlackOps.exe";
    const wchar_t *log_path = NULL;
    int wait_seconds = 30;
    int exit_code = INJ_EXIT_BAD_ARGS;
    int log_opened = 0;

    /* First pass: --log so subsequent argument diagnostics are captured. */
    for (int i = 1; i < argc; ++i) {
        if (wcscmp(argv[i], L"--log") == 0 && i + 1 < argc) {
            log_path = argv[++i];
            inj_log_open(log_path);
            log_opened = 1;
        }
    }
    for (int i = 1; i < argc; ++i) {
        if (wcscmp(argv[i], L"--dll") == 0 && i + 1 < argc) {
            dll_path = argv[++i];
        } else if (wcscmp(argv[i], L"--process") == 0 && i + 1 < argc) {
            process_name = argv[++i];
        } else if (wcscmp(argv[i], L"--wait") == 0 && i + 1 < argc) {
            wait_seconds = _wtoi(argv[++i]);
        } else if (wcscmp(argv[i], L"--log") == 0 && i + 1 < argc) {
            ++i; /* already handled above */
        } else if (wcscmp(argv[i], L"--help") == 0 || wcscmp(argv[i], L"-h") == 0) {
            log_usage();
            exit_code = INJ_EXIT_OK;
            goto done;
        } else {
            inj_log("Unknown or incomplete argument: %ls", argv[i]);
            log_usage();
            goto done;
        }
    }
    (void)log_opened;

    if (dll_path == NULL || dll_path[0] == L'\0') {
        inj_log("Missing required --dll argument");
        log_usage();
        goto done;
    }
    if (wait_seconds < 0) {
        wait_seconds = 0;
    }

    inj_log("Injector starting: process=%ls wait=%ds dll=%ls",
            process_name, wait_seconds, dll_path);

    DWORD pid = inj_wait_for_process(process_name, wait_seconds * 1000);
    if (pid == 0) {
        inj_log("Process %ls not found within %d seconds", process_name, wait_seconds);
        exit_code = INJ_EXIT_NO_PROCESS;
        goto done;
    }
    inj_log("Found %ls (PID %lu)", process_name, (unsigned long)pid);

    /* Inject immediately after process discovery: the IAT hook must be in
     * place before the game calls Direct3DCreate9. Waiting for a window here
     * can race the game's D3D initialization. A short settle delay lets Wine
     * finish mapping the process image without delaying until D3D startup. */
    Sleep(150);
    inj_log("Injecting before the game creates its D3D9 device (PID %lu)", (unsigned long)pid);

    exit_code = inj_inject_dll(pid, dll_path);
    if (exit_code == INJ_EXIT_OK) {
        inj_log("SUCCESS: mod menu DLL loaded into PID %lu", (unsigned long)pid);
    } else {
        inj_log("FAILED: injection error code %d", exit_code);
    }

done:
    LocalFree(argv);
    inj_log_close();
    return exit_code;
}
