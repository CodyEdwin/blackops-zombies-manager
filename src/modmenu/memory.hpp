/*
 * memory.hpp - Safe in-process memory access and byte-pattern scanning.
 *
 * The overlay runs inside BlackOps.exe, so module-relative addresses are
 * stable across Wine prefixes and restarts for the same executable build.
 */
#ifndef ZM_MEMORY_HPP
#define ZM_MEMORY_HPP

#include <windows.h>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace mem {

/* Main module (BlackOps.exe) base and PE SizeOfImage. */
uintptr_t main_base();
size_t main_size();

/* Module base by name, e.g. L"d3d9.dll"; 0 if not loaded. */
uintptr_t module_base(const wchar_t *name);

/* TRUE when every page in [addr, addr+size) is committed and readable. */
bool is_readable(uintptr_t addr, size_t size);

/* TRUE when every page in [addr, addr+size) is committed and writable. */
bool is_writable(uintptr_t addr, size_t size);

/* Copy memory with page readability checks. Returns false on failure. */
bool read_bytes(uintptr_t addr, void *out, size_t size);

/* Copy memory and temporarily lift write protection where necessary. */
bool write_bytes(uintptr_t addr, const void *data, size_t size);

/* Typed helpers. */
template <typename T>
bool read(uintptr_t addr, T &out)
{
    return read_bytes(addr, &out, sizeof(T));
}

template <typename T>
bool write(uintptr_t addr, const T &value)
{
    return write_bytes(addr, &value, sizeof(T));
}

/* Parse a pattern like "E8 ? ? ? ? 8B 0D" or "8B0D????????" and return the
 * first match inside executable/readable sections of the main module. */
uintptr_t pattern_scan(const char *pattern);

/* Return up to max_results matches of pattern within the main module. */
std::vector<uintptr_t> pattern_scan_all(const char *pattern, size_t max_results = 16);

/* Parse pattern text into byte/wildcard entries; exposed for tests. */
struct PatternByte {
    uint8_t value;
    bool wildcard;
};
bool parse_pattern(const char *pattern, std::vector<PatternByte> &out);

/* Read a NUL-terminated ASCII string up to max_len bytes. */
std::string read_string(uintptr_t addr, size_t max_len = 64);

} /* namespace mem */

#endif /* ZM_MEMORY_HPP */
