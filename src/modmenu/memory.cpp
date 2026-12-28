/*
 * memory.cpp - Safe in-process memory access and byte-pattern scanning.
 */
#include "memory.hpp"

#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>

namespace mem {

namespace {

bool protect_allows_read(DWORD protect)
{
    if ((protect & PAGE_GUARD) != 0 || protect == PAGE_NOACCESS) {
        return false;
    }
    DWORD base = protect & 0xFF;
    return base == PAGE_READONLY || base == PAGE_READWRITE ||
           base == PAGE_WRITECOPY || base == PAGE_EXECUTE_READ ||
           base == PAGE_EXECUTE_READWRITE || base == PAGE_EXECUTE_WRITECOPY;
}

bool protect_allows_write(DWORD protect)
{
    if ((protect & PAGE_GUARD) != 0 || protect == PAGE_NOACCESS) {
        return false;
    }
    DWORD base = protect & 0xFF;
    return base == PAGE_READWRITE || base == PAGE_WRITECOPY ||
           base == PAGE_EXECUTE_READWRITE || base == PAGE_EXECUTE_WRITECOPY;
}

/* VirtualQuery loop used by is_readable/is_writable. */
bool range_has_access(uintptr_t addr, size_t size, bool want_write)
{
    if (addr == 0 || size == 0) {
        return false;
    }
    uintptr_t cur = addr;
    uintptr_t end = addr + size;
    if (end < addr) {
        return false; /* overflow */
    }
    while (cur < end) {
        MEMORY_BASIC_INFORMATION mbi;
        if (VirtualQuery((LPCVOID)cur, &mbi, sizeof(mbi)) == 0) {
            return false;
        }
        if (mbi.State != MEM_COMMIT) {
            return false;
        }
        if (want_write ? !protect_allows_write(mbi.Protect)
                       : !protect_allows_read(mbi.Protect)) {
            return false;
        }
        uintptr_t region_end = (uintptr_t)mbi.BaseAddress + mbi.RegionSize;
        if (region_end <= cur) {
            return false;
        }
        cur = region_end;
    }
    return true;
}

bool pattern_matches(const uint8_t *data, const std::vector<PatternByte> &pattern)
{
    for (size_t i = 0; i < pattern.size(); ++i) {
        if (!pattern[i].wildcard && data[i] != pattern[i].value) {
            return false;
        }
    }
    return true;
}

void scan_range(uintptr_t start, size_t size, const std::vector<PatternByte> &pattern,
                std::vector<uintptr_t> &results, size_t max_results)
{
    if (size < pattern.size() || pattern.empty()) {
        return;
    }
    const uint8_t *base = reinterpret_cast<const uint8_t *>(start);
    size_t limit = size - pattern.size();
    for (size_t i = 0; i <= limit; ++i) {
        if (pattern_matches(base + i, pattern)) {
            results.push_back(start + i);
            if (results.size() >= max_results) {
                return;
            }
        }
    }
}

} /* namespace */

uintptr_t main_base()
{
    return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
}

size_t main_size()
{
    HMODULE module = GetModuleHandleW(nullptr);
    if (module == nullptr) {
        return 0;
    }
    auto *base = reinterpret_cast<const uint8_t *>(module);
    auto *dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0) {
        return 0;
    }
    auto *nt = reinterpret_cast<const IMAGE_NT_HEADERS32 *>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) {
        return 0;
    }
    return nt->OptionalHeader.SizeOfImage;
}

uintptr_t module_base(const wchar_t *name)
{
    HMODULE module = GetModuleHandleW(name);
    return reinterpret_cast<uintptr_t>(module);
}

bool is_readable(uintptr_t addr, size_t size)
{
    return range_has_access(addr, size, false);
}

bool is_writable(uintptr_t addr, size_t size)
{
    return range_has_access(addr, size, true);
}

bool read_bytes(uintptr_t addr, void *out, size_t size)
{
    if (out == nullptr || !is_readable(addr, size)) {
        return false;
    }
    memcpy(out, reinterpret_cast<const void *>(addr), size);
    return true;
}

bool write_bytes(uintptr_t addr, const void *data, size_t size)
{
    if (data == nullptr || size == 0 || addr == 0) {
        return false;
    }
    /* Validate the target is committed/readable before changing protection. */
    if (!is_readable(addr, size)) {
        return false;
    }

    struct SavedProtect {
        void *page;
        DWORD protect;
    };
    std::vector<SavedProtect> saved;
    uintptr_t start_page = addr & ~(uintptr_t)0xFFF;
    uintptr_t end_page = (addr + size + 0xFFF) & ~(uintptr_t)0xFFF;

    for (uintptr_t page = start_page; page < end_page; page += 0x1000) {
        MEMORY_BASIC_INFORMATION mbi;
        if (VirtualQuery((LPCVOID)page, &mbi, sizeof(mbi)) == 0) {
            for (const SavedProtect &sp : saved) {
                DWORD ignored = 0;
                VirtualProtect(sp.page, 0x1000, sp.protect, &ignored);
            }
            return false;
        }
        if (!protect_allows_write(mbi.Protect)) {
            DWORD old = 0;
            if (!VirtualProtect((LPVOID)page, 0x1000, PAGE_EXECUTE_READWRITE, &old)) {
                for (const SavedProtect &sp : saved) {
                    DWORD ignored = 0;
                    VirtualProtect(sp.page, 0x1000, sp.protect, &ignored);
                }
                return false;
            }
            saved.push_back({ (void *)page, old });
        }
    }

    memcpy(reinterpret_cast<void *>(addr), data, size);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<LPCVOID>(addr), size);

    for (const SavedProtect &sp : saved) {
        DWORD ignored = 0;
        VirtualProtect(sp.page, 0x1000, sp.protect, &ignored);
    }
    return true;
}

bool parse_pattern(const char *pattern, std::vector<PatternByte> &out)
{
    out.clear();
    if (pattern == nullptr) {
        return false;
    }
    const char *p = pattern;
    while (*p != '\0') {
        while (*p != '\0' && std::isspace(static_cast<unsigned char>(*p))) {
            ++p;
        }
        if (*p == '\0') {
            break;
        }
        const char *start = p;
        while (*p != '\0' && !std::isspace(static_cast<unsigned char>(*p))) {
            ++p;
        }
        size_t len = static_cast<size_t>(p - start);
        if ((len == 1 && start[0] == '?') ||
            (len == 2 && start[0] == '?' && start[1] == '?')) {
            out.push_back({ 0, true });
        } else if (len == 2 && std::isxdigit(static_cast<unsigned char>(start[0])) &&
                   std::isxdigit(static_cast<unsigned char>(start[1]))) {
            auto hex = [](char c) -> int {
                if (c >= '0' && c <= '9') return c - '0';
                if (c >= 'a' && c <= 'f') return c - 'a' + 10;
                return c - 'A' + 10;
            };
            out.push_back({ (uint8_t)((hex(start[0]) << 4) | hex(start[1])), false });
        } else {
            return false;
        }
    }
    return !out.empty();
}

std::vector<uintptr_t> pattern_scan_all(const char *pattern, size_t max_results)
{
    std::vector<uintptr_t> results;
    std::vector<PatternByte> parsed;
    if (!parse_pattern(pattern, parsed)) {
        return results;
    }
    uintptr_t base = main_base();
    size_t size = main_size();
    if (base == 0 || size == 0) {
        return results;
    }

    uintptr_t cursor = base;
    uintptr_t end = base + size;
    while (cursor < end && results.size() < max_results) {
        MEMORY_BASIC_INFORMATION mbi;
        if (VirtualQuery((LPCVOID)cursor, &mbi, sizeof(mbi)) == 0) {
            break;
        }
        uintptr_t region_end = (uintptr_t)mbi.BaseAddress + mbi.RegionSize;
        if (mbi.State == MEM_COMMIT && protect_allows_read(mbi.Protect) &&
            (mbi.Protect & PAGE_GUARD) == 0) {
            uintptr_t scan_start = cursor;
            uintptr_t scan_end = region_end < end ? region_end : end;
            /* Avoid reading page zero or non-user memory defensively. */
            if (scan_start >= 0x10000 && scan_end > scan_start) {
                scan_range(scan_start, scan_end - scan_start, parsed, results, max_results);
            }
        }
        if (region_end <= cursor) {
            break;
        }
        cursor = region_end;
    }
    return results;
}

uintptr_t pattern_scan(const char *pattern)
{
    std::vector<uintptr_t> hits = pattern_scan_all(pattern, 1);
    return hits.empty() ? 0 : hits[0];
}

std::string read_string(uintptr_t addr, size_t max_len)
{
    std::string out;
    for (size_t i = 0; i < max_len; ++i) {
        char c = '\0';
        if (!read(addr + i, c)) {
            break;
        }
        if (c == '\0') {
            break;
        }
        out.push_back(c);
    }
    return out;
}

} /* namespace mem */
