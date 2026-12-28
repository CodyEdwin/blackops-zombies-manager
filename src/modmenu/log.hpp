/*
 * log.hpp - Lightweight file logger for the injected mod menu DLL.
 *
 * The launcher passes ZOMBIES_MANAGER_LOG as a Wine path (Z:\...\modmenu.log).
 * If the variable is absent we fall back to %TEMP%\zombies_modmenu.log so the
 * DLL can still be injected manually during development.
 */
#ifndef ZM_LOG_HPP
#define ZM_LOG_HPP

#include <string>

namespace zm_log {

/* Append one timestamped line to the log file. Thread-safe. */
void write(const char *level, const char *fmt, ...);

/* Return the resolved log path (for the Settings/About tab). */
std::string path();

} /* namespace zm_log */

#define ZM_LOG_INFO(...)  zm_log::write("INFO", __VA_ARGS__)
#define ZM_LOG_WARN(...)  zm_log::write("WARN", __VA_ARGS__)
#define ZM_LOG_ERROR(...) zm_log::write("ERROR", __VA_ARGS__)

#endif /* ZM_LOG_HPP */
