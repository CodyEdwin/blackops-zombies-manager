/*
 * injector/log.h - Logging for the 32-bit injector helper.
 *
 * Every line is written to stdout (captured by Wine) and, when --log was
 * supplied, appended to a UTF-8 file at that Windows path (the manager passes
 * a Wine Z:\ path under ~/.local/state/blackops-zombies-manager/logs).
 */
#ifndef INJ_LOG_H
#define INJ_LOG_H

#include <wchar.h>

void inj_log_open(const wchar_t *path);
void inj_log_close(void);
void inj_log(const char *fmt, ...);

#endif /* INJ_LOG_H */
