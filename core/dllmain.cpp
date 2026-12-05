// dllmain.cpp —— wxwork_hook.dll 入口
//
// 注入后流程：
//   DllMain(PROCESS_ATTACH) → 起引导线程（不在 loader lock 里干重活）
//   引导线程：MinHook 初始化 → 加载偏移 + 装收消息 Hook → 启动 /msg 推送线程
//            → 阻塞运行 /api 服务
#include "config.h"
#include "hook_engine.h"
#include "http_server.h"
#include "msg_push.h"
#include "wechat/wx_api.h"
#include "wechat/wx_hooks.h"

#include <windows.h>

namespace {

DWORD WINAPI Bootstrap(LPVOID) {
    // 读配置（环境变量）
    (void)vwork::Config::Get();

    // Hook 引擎
    if (!vwork::HookEngine::Init())
        return 1;

    // 加载偏移 + 安装收消息 Hook（偏移没填也不致命，发消息等仍可用）
    vwork::wx::InitApi();

    // 启动 /msg 后台推送
    vwork::StartMsgPump();

    // 运行 /api 服务（阻塞本线程）
    vwork::RunHttpServer();

    // 走到这里说明服务停了，收尾
    vwork::StopMsgPump();
    vwork::wx::RemoveRecvHook();
    vwork::HookEngine::Uninit();
    return 0;
}

} // namespace

BOOL APIENTRY DllMain(HMODULE mod, DWORD reason, LPVOID) {
    switch (reason) {
        case DLL_PROCESS_ATTACH: {
            DisableThreadLibraryCalls(mod);
            HANDLE t = CreateThread(nullptr, 0, Bootstrap, nullptr, 0, nullptr);
            if (t) CloseHandle(t);
            break;
        }
        case DLL_PROCESS_DETACH:
            vwork::StopHttpServer();
            break;
    }
    return TRUE;
}
