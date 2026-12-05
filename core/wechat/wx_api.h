#pragma once
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

// ===========================================================================
// 企业微信内部能力的 C++ 包装层
// ---------------------------------------------------------------------------
// 每个函数：Resolve(偏移) → 按正确调用约定调用 WXWork 内部函数 → 整理成 json。
//
// ⚠️ 真实的函数签名/调用约定/参数结构体必须对**目标版本**核实。企业微信 32 位进程
// 内部函数多为 __thiscall（ecx=this）或 __fastcall，参数常是自研 String 结构体
// （见 wx_types.h）。下面给出的是**调用脚手架 + 最常见签名假设**，并在偏移未解析时
// 返回明确的 "unresolved" 错误而不是崩溃。把真实签名按注释改好即可。
// ===========================================================================

namespace vwork {
namespace wx {

using nlohmann::json;

// 统一返回：{ ok:bool, data?:..., error?:string }
json LoginStatus();
json SelfInfo();

json SendText(const std::string& user_id, const std::string& msg);
json SendAtText(const std::string& room_id, const std::string& msg,
                const std::vector<std::string>& at_list);
json SendImage(const std::string& user_id, const std::string& image_path);
json SendFile(const std::string& user_id, const std::string& file_path);

json ContactList();
json ContactDetail(const std::string& user_id);
json RoomList();
json RoomMembers(const std::string& room_id);

json CdnUploadImage(const std::string& image_path);

// 初始化：加载偏移、安装收消息 Hook。bootstrap 阶段调用一次。
bool InitApi();

} // namespace wx
} // namespace vwork
