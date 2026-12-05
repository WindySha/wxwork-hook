#pragma once
#include <cstdint>
#include <string>
#include <windows.h>

// ===========================================================================
// 企业微信内部数据类型的编组（marshaling）辅助
// ---------------------------------------------------------------------------
// 企业微信 PC（和微信一样）在内部用自定义的字符串结构体在函数间传参，而不是
// 裸 char*。常见两种布局（32 位）：
//
//  (A) 类 std::string / 自研 String（UTF-8）：
//        struct WxStr { char*  ptr; uint32_t len; uint32_t cap; ... };
//  (B) 类 std::wstring / QString（UTF-16）：
//        struct WxWStr{ wchar_t* ptr; uint32_t len; uint32_t cap; ... };
//
// 真实布局（尤其 small-string optimization、是否带 cap、字段顺序）必须对**目标
// 版本**用 REA/调试器核实（见 docs/OFFSET_DISCOVERY.md）。这里给出最常见的、可直接
// 用于 5.x 系列的参考布局，并集中到一处，便于你按实测调整。
// ===========================================================================

namespace vwork {
namespace wx {

// --- UTF-8 内部串（布局 A）------------------------------------------------
// 注意：很多版本没有独立 cap 字段，或字段数更多。按实测增删。
struct WxString {
    const char* ptr = nullptr;
    uint32_t    len = 0;
    uint32_t    cap = 0;
    uint32_t    _pad0 = 0;   // 占位：不同版本尾部字段不一，保守多留
    uint32_t    _pad1 = 0;

    WxString() = default;
    explicit WxString(const std::string& s)
        : ptr(s.c_str()), len((uint32_t)s.size()), cap((uint32_t)s.size()) {}

    std::string str() const {
        return (ptr && len) ? std::string(ptr, len) : std::string();
    }
};

// --- UTF-16 内部串（布局 B）----------------------------------------------
struct WxWString {
    const wchar_t* ptr = nullptr;
    uint32_t       len = 0;
    uint32_t       cap = 0;
    uint32_t       _pad0 = 0;
    uint32_t       _pad1 = 0;

    WxWString() = default;
    std::wstring wstr() const {
        return (ptr && len) ? std::wstring(ptr, len) : std::wstring();
    }
};

// --- 编码转换（HTTP 侧统一用 UTF-8）--------------------------------------
inline std::wstring Utf8ToW(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}
inline std::string WToUtf8(const std::wstring& w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(),
                                nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(),
                        s.data(), n, nullptr, nullptr);
    return s;
}

// 临时 UTF-8 内部串，保证其底层缓冲在调用期间存活。
class ScopedWxString {
public:
    explicit ScopedWxString(std::string s) : buf_(std::move(s)) {
        v_.ptr = buf_.c_str();
        v_.len = (uint32_t)buf_.size();
        v_.cap = (uint32_t)buf_.size();
    }
    WxString* operator&() { return &v_; }
    WxString& get()       { return v_; }
private:
    std::string buf_;
    WxString    v_;
};

} // namespace wx
} // namespace vwork
