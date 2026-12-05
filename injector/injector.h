#pragma once
#include <string>
#include <windows.h>

namespace vwork {

struct InjectOptions {
    std::wstring dll_path;      // 要注入的 wxwork_hook.dll 全路径
    std::wstring exe_path;      // WXWork.exe 全路径（为空则从注册表查找）
    unsigned short api_port = 8989;   // DLL 对外 /api 端口
    unsigned short msg_port = 9000;   // 回调 /msg 端口
    std::wstring   key;        // 可选授权/标识 key（经环境变量传给 DLL）
};

// 启用 SeDebugPrivilege（跨进程写内存/建远程线程需要）。
bool EnableDebugPrivilege();

// 从注册表 HKCU\Software\Tencent\WXWork 推断安装目录 → 拼出 WXWork.exe。
// 失败返回空串。
std::wstring FindWXWorkExe();

// 在目标进程里用 CreateRemoteThread(LoadLibraryW, dll_path) 注入。
// 返回被加载模块的句柄值（远程地址）或 0。
bool InjectDll(HANDLE process, const std::wstring& dll_path);

// 完整流程：设环境变量 → 挂起创建 WXWork → 注入 → 恢复。
// 返回进程 PID 或 0。
DWORD LaunchAndInject(const InjectOptions& opt);

// 已在运行时：按名字找到 WXWork.exe 的 PID（0 表示没找到）。
DWORD FindProcessByName(const wchar_t* image_name);

} // namespace vwork
