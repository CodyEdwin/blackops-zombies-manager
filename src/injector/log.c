/*
 * injector/log.c - Logging implementation for the injector helper.
 */
#include "log.h"

#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static FILE *g_log_file = NULL;

void inj_log_open(const wchar_t *path)
{
    if (path == NULL || path[0] == L'\0') {
        return;
    }
    /* "a" appends across launch attempts so the manager can show the latest
     * injector outcome without truncating history. */
    /* Plain byte stream (our messages are ASCII) so every text reader -
     * including the manager UI - sees clean UTF-8 and no BOM. */
    g_log_file = _wfopen(path, L"a");
    if (g_log_file == NULL) {
        fprintf(stderr, "[injector] warning: cannot open log file (error %lu)\n",
                (unsigned long)GetLastError());
    }
}

void inj_log_close(void)
{
    if (g_log_file != NULL) {
        fflush(g_log_file);
        fclose(g_log_file);
        g_log_file = NULL;
    }
}

void inj_log(const char *fmt, ...)
{
    char message[2048];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(message, sizeof(message), fmt, ap);
    va_end(ap);

    time_t now = time(NULL);
    struct tm *tm_info = localtime(&now);
    char stamp[32] = "?";
    if (tm_info != NULL) {
        strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", tm_info);
    }

    printf("[%s] %s\n", stamp, message);
    fflush(stdout);
    if (g_log_file != NULL) {
        fprintf(g_log_file, "[%s] %s\n", stamp, message);
        fflush(g_log_file);
    }
}
