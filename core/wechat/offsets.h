#pragma once
#include <cstdint>
#include <string>

namespace vwork {

// 对接企业微信内部函数所需的地址信息。
// 两种定位方式，任选其一（优先 pattern，回退 rva）：
//   - rva:     相对 WXWork 主模块基址的偏移（简单，但每版本都变）
//   - pattern: 指令特征码（耐升级，推荐）
struct FnLoc {
    uint32_t    rva = 0;         // 0 表示不用 rva
    std::string pattern;        // 空表示不用特征码
    int32_t     pattern_adjust = 0;  // 命中后 +adjust 得到真正入口（如跳过前导指令）
    bool        is_rel_call = false; // 命中处是 call rel32，需 ResolveRelCall
};

// 全部需要解析的目标。字段名与 offsets.json 的 key 对应。
struct Offsets {
    std::string version;        // 适配的 WXWork 版本，如 "5.0.12.6018"
    std::string module;         // 主模块名，通常 "WXWork.exe" 或某 dll

    FnLoc get_login_status;     // 查询是否已登录
    FnLoc get_self_info;        // 取当前登录者信息
    FnLoc send_text;            // 发送文本消息
    FnLoc send_at_text;         // 发送带 @ 的文本（群）
    FnLoc send_image;           // 发送图片
    FnLoc send_file;            // 发送文件
    FnLoc get_contacts;         // 取通讯录/好友列表
    FnLoc get_rooms;            // 取群列表
    FnLoc get_room_members;     // 取群成员
    FnLoc cdn_upload;           // CDN 上传
    FnLoc recv_msg_handler;     // 收消息处理函数（用于 Hook）

    // 关键全局对象的取法（很多内部函数是 __thiscall，需要 this 指针，
    // 通常来自某个管理器单例的 getInstance）。
    FnLoc get_msg_mgr;          // 消息管理器单例
    FnLoc get_contact_mgr;      // 通讯录管理器单例
};

// 从 json 加载（路径为空则取 DLL 同目录 offsets.json）。失败返回 false。
bool LoadOffsets(const std::string& json_path = "");

// 取已加载的偏移表。
const Offsets& GetOffsets();

// 按 FnLoc 解析出进程内绝对地址（优先 pattern，回退 rva）。0 表示解析失败。
uintptr_t Resolve(const FnLoc& loc);

} // namespace vwork
