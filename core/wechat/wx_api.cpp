#include "wx_api.h"
#include "offsets.h"
#include "wx_types.h"
#include "wx_hooks.h"

#include <cstdint>

namespace vwork {
namespace wx {

// --- 统一返回构造 ---------------------------------------------------------
static json Err(const std::string& what) {
    return json{{"ok", false}, {"error", what}};
}
static json Unresolved(const char* fn) {
    return json{{"ok", false},
                {"error", std::string("offset unresolved: ") + fn +
                          " —— 请在 offsets.json 填入该版本的 rva/pattern"}};
}
static json Ok(json data = json::object()) {
    return json{{"ok", true}, {"data", std::move(data)}};
}

// ===========================================================================
// 下面每个函数的「签名假设」都标在注释里。企业微信 32 位内部函数的典型形态：
//   __thiscall  R f(void* this, Args...)    // ecx = this（某管理器单例）
//   __fastcall  R f(void* ecx, void* edx, Args...)
// 参数里的字符串多为 wx::WxString*（UTF-8 内部串，见 wx_types.h）。
// 用显式 calling-convention typedef + Resolve() 得到的地址来调用。
// ===========================================================================

// ---- 登录状态 ------------------------------------------------------------
// 假设：int __cdecl get_login_status()  返回 0/1
using FnLoginStatus = int(__cdecl*)();
json LoginStatus() {
    uintptr_t fn = Resolve(GetOffsets().get_login_status);
    if (!fn) {
        // 偏移未填时，退化为「模块已加载即视为进程在」——仅占位，真实应读内部状态。
        return json{{"ok", true}, {"data", {{"status", 0}}},
                    {"note", "get_login_status 未解析，返回占位 0"}};
    }
    int status = reinterpret_cast<FnLoginStatus>(fn)();
    return Ok(json{{"status", status ? 1 : 0}});
}

// ---- 自己的信息 ----------------------------------------------------------
// 假设：void __thiscall get_self_info(void* mgr, SelfInfoStruct* out)
// 真实多为填充一个结构体；这里给出「取管理器单例 → 调用 → 读结构体字段」的骨架。
json SelfInfo() {
    uintptr_t getmgr = Resolve(GetOffsets().get_msg_mgr);
    uintptr_t fn     = Resolve(GetOffsets().get_self_info);
    if (!fn) return Unresolved("get_self_info");

    // 典型写法（需按真实签名改）：
    //   void* mgr = ((void*(__cdecl*)())getmgr)();
    //   SelfInfo si{};  ((void(__thiscall*)(void*, SelfInfo*))fn)(mgr, &si);
    //   return Ok({{"wxid", si.wxid.str()}, {"name", si.name.str()}, ...});
    (void)getmgr;
    return Err("SelfInfo: 需按目标版本结构体布局实现（见注释）");
}

// ---- 发送文本 ------------------------------------------------------------
// 假设（最常见）：
//   void __thiscall send_text(void* msgMgr, WxString* toUser, WxString* text)
// 其中 msgMgr 来自 get_msg_mgr 单例。
using FnGetMgr   = void*(__cdecl*)();
using FnSendText = void(__thiscall*)(void* self, WxString* to, WxString* text);
json SendText(const std::string& user_id, const std::string& msg) {
    if (user_id.empty()) return Err("user_id 为空");
    uintptr_t fn = Resolve(GetOffsets().send_text);
    if (!fn) return Unresolved("send_text");

    void* mgr = nullptr;
    if (uintptr_t gm = Resolve(GetOffsets().get_msg_mgr))
        mgr = reinterpret_cast<FnGetMgr>(gm)();

    ScopedWxString to(user_id), text(msg);
    // __thiscall：第一个参数进 ecx。MSVC 下用函数指针 __thiscall 即可自动处理。
    reinterpret_cast<FnSendText>(fn)(mgr, &to, &text);
    return Ok(json{{"sent", true}, {"to", user_id}});
}

// ---- 发送群 @ 文本 -------------------------------------------------------
// 假设：void __thiscall send_at_text(void* mgr, WxString* room,
//                                    WxString* text, WxStringList* atList)
json SendAtText(const std::string& room_id, const std::string& msg,
                const std::vector<std::string>& at_list) {
    if (room_id.empty()) return Err("room_id 为空");
    uintptr_t fn = Resolve(GetOffsets().send_at_text);
    if (!fn) return Unresolved("send_at_text");
    // at_list 需要构造成企业微信内部的 vector<WxString>（布局按实测）。
    (void)msg; (void)at_list;
    return Err("SendAtText: 需按目标版本的 at-list 容器布局实现");
}

// ---- 发送图片/文件 -------------------------------------------------------
// 假设：void __thiscall send_media(void* mgr, WxString* toUser, WxString* localPath)
using FnSendPath = void(__thiscall*)(void* self, WxString* to, WxString* path);
static json SendByPath(const FnLoc& loc, const char* name,
                       const std::string& user_id, const std::string& path) {
    if (user_id.empty() || path.empty()) return Err("user_id/path 为空");
    uintptr_t fn = Resolve(loc);
    if (!fn) return Unresolved(name);
    void* mgr = nullptr;
    if (uintptr_t gm = Resolve(GetOffsets().get_msg_mgr))
        mgr = reinterpret_cast<FnGetMgr>(gm)();
    ScopedWxString to(user_id), p(path);
    reinterpret_cast<FnSendPath>(fn)(mgr, &to, &p);
    return Ok(json{{"sent", true}, {"to", user_id}, {"path", path}});
}
json SendImage(const std::string& user_id, const std::string& image_path) {
    return SendByPath(GetOffsets().send_image, "send_image", user_id, image_path);
}
json SendFile(const std::string& user_id, const std::string& file_path) {
    return SendByPath(GetOffsets().send_file, "send_file", user_id, file_path);
}

// ---- 通讯录 / 群 ---------------------------------------------------------
// 这些函数通常返回/填充内部容器（vector<Contact>），需要遍历内部结构体数组，
// 把每个节点的字段（wxid/name/...）读出来。布局版本相关，骨架如下。
json ContactList() {
    uintptr_t fn = Resolve(GetOffsets().get_contacts);
    if (!fn) return Unresolved("get_contacts");
    // void* mgr = get_contact_mgr();
    // InnerVector<Contact> v; ((void(__thiscall*)(void*, InnerVector<Contact>*))fn)(mgr, &v);
    // for (auto& c : v) out.push_back({{"wxid", c.wxid.str()}, {"name", c.name.str()}});
    return Err("ContactList: 需按目标版本的 Contact 结构体 + 容器布局实现");
}
json ContactDetail(const std::string& user_id) {
    if (user_id.empty()) return Err("user_id 为空");
    return Err("ContactDetail: 需按目标版本实现");
}
json RoomList() {
    uintptr_t fn = Resolve(GetOffsets().get_rooms);
    if (!fn) return Unresolved("get_rooms");
    return Err("RoomList: 需按目标版本的 Room 结构体 + 容器布局实现");
}
json RoomMembers(const std::string& room_id) {
    if (room_id.empty()) return Err("room_id 为空");
    uintptr_t fn = Resolve(GetOffsets().get_room_members);
    if (!fn) return Unresolved("get_room_members");
    return Err("RoomMembers: 需按目标版本实现");
}

// ---- CDN 上传 ------------------------------------------------------------
json CdnUploadImage(const std::string& image_path) {
    if (image_path.empty()) return Err("image_path 为空");
    uintptr_t fn = Resolve(GetOffsets().cdn_upload);
    if (!fn) return Unresolved("cdn_upload");
    return Err("CdnUploadImage: 需按目标版本实现（通常返回 cdnkey/aeskey/fileid）");
}

// ---- 初始化 --------------------------------------------------------------
bool InitApi() {
    LoadOffsets();              // 加载 offsets.json（失败也继续，函数会各自报 unresolved）
    return InstallRecvHook();   // 安装收消息 Hook（见 wx_hooks.cpp）
}

} // namespace wx
} // namespace vwork
