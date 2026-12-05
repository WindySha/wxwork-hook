#include "pattern_scan.h"

#include <vector>
#include <windows.h>
#include <psapi.h>

#pragma comment(lib, "psapi.lib")

namespace vwork {

namespace {
// 把 "8B 45 ? E8" 解析成 (字节, 是否通配) 序列。
struct Pat { std::vector<uint8_t> bytes; std::vector<bool> mask; };

Pat ParsePattern(const std::string& s) {
    Pat p;
    auto hex = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    for (size_t i = 0; i < s.size();) {
        if (s[i] == ' ') { ++i; continue; }
        if (s[i] == '?') {
            p.bytes.push_back(0);
            p.mask.push_back(false);
            i += (i + 1 < s.size() && s[i + 1] == '?') ? 2 : 1;
        } else {
            int hi = hex(s[i]), lo = (i + 1 < s.size()) ? hex(s[i + 1]) : -1;
            if (hi < 0 || lo < 0) { ++i; continue; }
            p.bytes.push_back((uint8_t)((hi << 4) | lo));
            p.mask.push_back(true);
            i += 2;
        }
    }
    return p;
}
} // namespace

uintptr_t GetModuleRange(const char* module_name, size_t* size_out) {
    HMODULE mod = GetModuleHandleA(module_name);
    if (!mod) return 0;
    MODULEINFO mi{};
    if (!GetModuleInformation(GetCurrentProcess(), mod, &mi, sizeof(mi))) return 0;
    if (size_out) *size_out = mi.SizeOfImage;
    return reinterpret_cast<uintptr_t>(mi.lpBaseOfDll);
}

uintptr_t PatternScanRange(uintptr_t begin, uintptr_t end, const std::string& pattern) {
    Pat p = ParsePattern(pattern);
    if (p.bytes.empty() || end <= begin) return 0;
    const size_t n = p.bytes.size();
    for (uintptr_t a = begin; a + n <= end; ++a) {
        const uint8_t* cur = reinterpret_cast<const uint8_t*>(a);
        bool hit = true;
        for (size_t j = 0; j < n; ++j) {
            if (p.mask[j] && cur[j] != p.bytes[j]) { hit = false; break; }
        }
        if (hit) return a;
    }
    return 0;
}

uintptr_t PatternScan(const char* module_name, const std::string& pattern) {
    size_t size = 0;
    uintptr_t base = GetModuleRange(module_name, &size);
    if (!base) return 0;
    // 只扫可执行代码段通常更快更稳，这里为通用起见扫整个映像。
    // MSVC 下用 SEH 兜底（PAGE_NOACCESS 读取会触发异常）；MinGW/GCC 无 MSVC 风格 SEH，
    // 直接扫描——模块映像是连续已映射内存，在 [base, base+SizeOfImage) 内读取是安全的。
#ifdef _MSC_VER
    __try {
        return PatternScanRange(base, base + size, pattern);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
#else
    return PatternScanRange(base, base + size, pattern);
#endif
}

uintptr_t ResolveRelCall(uintptr_t call_site) {
    if (!call_site) return 0;
    uint8_t op = *reinterpret_cast<uint8_t*>(call_site);
    if (op != 0xE8 && op != 0xE9) return 0;  // call rel32 / jmp rel32
    int32_t rel = *reinterpret_cast<int32_t*>(call_site + 1);
    return call_site + 5 + rel;
}

} // namespace vwork
