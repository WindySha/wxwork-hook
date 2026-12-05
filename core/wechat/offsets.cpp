#include "offsets.h"
#include "pattern_scan.h"

#include <fstream>
#include <mutex>
#include <windows.h>
#include <nlohmann/json.hpp>

using nlohmann::json;

namespace vwork {

static Offsets g_offsets;
static std::once_flag g_loaded;

static std::string DllDir() {
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                       GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&DllDir), &self);
    wchar_t buf[MAX_PATH]{};
    GetModuleFileNameW(self, buf, MAX_PATH);
    std::wstring p = buf;
    size_t slash = p.find_last_of(L"\\/");
    if (slash != std::wstring::npos) p.resize(slash + 1);
    int n = WideCharToMultiByte(CP_UTF8, 0, p.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, p.c_str(), -1, s.data(), n, nullptr, nullptr);
    if (!s.empty() && s.back() == '\0') s.pop_back();
    return s;
}

static FnLoc ParseFn(const json& j, const char* key) {
    FnLoc f;
    if (!j.contains(key)) return f;
    const json& o = j.at(key);
    if (o.is_number_integer() || o.is_number_unsigned()) {  // 允许直接写 rva
        f.rva = o.get<uint32_t>();
        return f;
    }
    if (o.contains("rva"))     f.rva     = o.at("rva").get<uint32_t>();
    if (o.contains("pattern")) f.pattern = o.at("pattern").get<std::string>();
    if (o.contains("adjust"))  f.pattern_adjust = o.at("adjust").get<int32_t>();
    if (o.contains("rel_call"))f.is_rel_call = o.at("rel_call").get<bool>();
    return f;
}

bool LoadOffsets(const std::string& json_path) {
    std::string path = json_path.empty() ? (DllDir() + "offsets.json") : json_path;
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    json j;
    try { in >> j; } catch (...) { return false; }

    Offsets o;
    o.version = j.value("version", "");
    o.module  = j.value("module", "WXWork.exe");
    const json& f = j.value("functions", json::object());

    o.get_login_status  = ParseFn(f, "get_login_status");
    o.get_self_info     = ParseFn(f, "get_self_info");
    o.send_text         = ParseFn(f, "send_text");
    o.send_at_text      = ParseFn(f, "send_at_text");
    o.send_image        = ParseFn(f, "send_image");
    o.send_file         = ParseFn(f, "send_file");
    o.get_contacts      = ParseFn(f, "get_contacts");
    o.get_rooms         = ParseFn(f, "get_rooms");
    o.get_room_members  = ParseFn(f, "get_room_members");
    o.cdn_upload        = ParseFn(f, "cdn_upload");
    o.recv_msg_handler  = ParseFn(f, "recv_msg_handler");
    o.get_msg_mgr       = ParseFn(f, "get_msg_mgr");
    o.get_contact_mgr   = ParseFn(f, "get_contact_mgr");

    g_offsets = std::move(o);
    return true;
}

const Offsets& GetOffsets() {
    std::call_once(g_loaded, [] { LoadOffsets(); });
    return g_offsets;
}

uintptr_t Resolve(const FnLoc& loc) {
    const Offsets& o = GetOffsets();
    uintptr_t addr = 0;

    if (!loc.pattern.empty()) {
        addr = PatternScan(o.module.c_str(), loc.pattern);
        if (addr) {
            addr += loc.pattern_adjust;
            if (loc.is_rel_call) addr = ResolveRelCall(addr);
        }
    }
    if (!addr && loc.rva) {
        uintptr_t base = GetModuleRange(o.module.c_str(), nullptr);
        if (base) addr = base + loc.rva;
    }
    return addr;
}

} // namespace vwork
