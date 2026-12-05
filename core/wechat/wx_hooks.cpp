#include "wx_hooks.h"
#include "offsets.h"
#include "wx_types.h"
#include "../hook_engine.h"
#include "../msg_push.h"

#include <cstdint>
#include <nlohmann/json.hpp>

using nlohmann::json;

namespace vwork {
namespace wx {

// 收消息处理函数的「签名假设」：
//   企业微信每收到一条消息，会调用一个处理函数，第一个参数（通常 __thiscall 的 this
//   或某参数）指向一个「消息对象」，内部含 发送者/会话id/类型/内容 等字段（多为 WxString）。
//   我们 hook 它：先把原对象读成 json 推给 /msg，再调原函数。
//
// === WeCom 5.0.13.8035 架构提示（见 docs/WXWORK_5.0.13.8035.md）===
//   该版本是「通知(观察者)」架构：收到消息后 post 一个 NOTIFICATION_* 事件。更稳的做法不是
//   hook 某个 recv 函数，而是 hook「通知分发」函数，过滤下列事件名即可覆盖收消息/登录等：
//     NOTIFICATION_ADD_MSG
//     NOTIFICATION_PUSH_RECEIVE_CONVERSATION_MESSAGE
//     NOTIFICATION_SYNCED_NEW_VALID_MSGS / NOTIFICATION_SYNCED_VALID_MSG
//     NOTIFICATION_PROFILE_IO_DATA_LOGINED        (登录完成)
//     NOTIFICATION_PUSH_RECEIVE_PC_LOGIN_SUCCESS  (扫码登录成功)
//   把你定位到的「通知分发函数」填进 offsets.json 的 recv_msg_handler，并在 ParseMessage 里
//   按通知负载(payload)的字段偏移取值。若仍用传统 recv 函数，下面骨架同样适用。
//
// 真实签名/字段偏移必须按目标版本核实（见 docs/OFFSET_DISCOVERY.md 与 WXWORK_5.0.13.8035.md）。
// 这里按最常见的 __thiscall(void* msgObj) 处理，并给出字段读取骨架。
using FnRecv = void(__thiscall*)(void* msg_obj);
static FnRecv g_orig_recv = nullptr;
static uintptr_t g_recv_addr = 0;

// 消息对象内部布局（占位示例，字段偏移按实测改）：
struct RawMsg {
    // 例：+0x08 发送者wxid, +0x28 会话id(群/单聊), +0x48 内容, +0x68 类型
    // 这里不写死，交由下面按 offsets 读取；保留结构仅为可读性。
};

static json ParseMessage(void* msg_obj) {
    json m;
    m["raw_ptr"] = reinterpret_cast<uintptr_t>(msg_obj);
    // —— 真实实现：按字段偏移把 WxString 读出来 ——
    // auto* s = reinterpret_cast<uint8_t*>(msg_obj);
    // m["sender"]  = reinterpret_cast<WxString*>(s + 0x08)->str();
    // m["room_id"] = reinterpret_cast<WxString*>(s + 0x28)->str();
    // m["content"] = reinterpret_cast<WxString*>(s + 0x48)->str();
    // m["type"]    = *reinterpret_cast<uint32_t*>(s + 0x68);
    m["note"] = "消息字段偏移未填：请在 wx_hooks.cpp 的 ParseMessage 里按目标版本补全";
    return m;
}

// 假设原函数是 void __thiscall recv(void* msgObj)，即 msgObj 经 ecx 传入。
// x86 MSVC 下用 __fastcall(ecx, edx) 承接 __thiscall 最稳：第一参=ecx=msgObj。
// 若实测该函数还有栈参（如 __thiscall(this, MsgStruct*)），把签名改成
//   __fastcall DetourRecv(void* self, void* edx, void* msg)
// 并相应改 FnRecv 与 ParseMessage 的取参。
static void __fastcall DetourRecv(void* msg_obj, void* /*edx*/) {
    try {
        json m = ParseMessage(msg_obj);
        PushMessage(m.dump());        // 异步 POST 到 /msg
    } catch (...) { /* 不能让 hook 抛出影响宿主 */ }

    if (g_orig_recv)
        g_orig_recv(msg_obj);          // 转调原函数
}

bool InstallRecvHook() {
    g_recv_addr = Resolve(GetOffsets().recv_msg_handler);
    if (!g_recv_addr) return false;    // 未填偏移：跳过收消息，不影响发消息等
    if (!HookEngine::Create(reinterpret_cast<void*>(g_recv_addr),
                            reinterpret_cast<void*>(&DetourRecv),
                            reinterpret_cast<void**>(&g_orig_recv)))
        return false;
    return HookEngine::Enable(reinterpret_cast<void*>(g_recv_addr));
}

void RemoveRecvHook() {
    if (g_recv_addr) {
        HookEngine::Disable(reinterpret_cast<void*>(g_recv_addr));
        HookEngine::Remove(reinterpret_cast<void*>(g_recv_addr));
        g_recv_addr = 0;
    }
}

} // namespace wx
} // namespace vwork
