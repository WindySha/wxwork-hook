// injector.cpp —— 纯 Win32 DLL 注入器
//
// 机制对标原 inject_tool.exe（由其导入表还原）：
//   AdjustTokenPrivileges/OpenProcessToken/LookupPrivilegeValueW  → 提权 SeDebugPrivilege
//   RegOpenKeyExW/RegQueryValueExW                                → 读注册表找安装路径
//   SetEnvironmentVariableW + CreateProcessW(SUSPENDED)           → 带环境变量拉起进程
//   VirtualAllocEx + WriteProcessMemory + CreateRemoteThread(LoadLibraryW) → 注入
//   ResumeThread / WaitForSingleObject                            → 恢复主线程
//
// 端口通过环境变量传给 DLL（见 core/config.cpp）：
//   VWORK_API_PORT / VWORK_MSG_PORT / VWORK_KEY
#include "injector.h"

#include <tlhelp32.h>
#include <string>
#include <vector>

#pragma comment(lib, "advapi32.lib")

namespace vwork {

bool EnableDebugPrivilege() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(),
                          TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token)) {
        return false;
    }
    LUID luid{};
    bool ok = false;
    if (LookupPrivilegeValueW(nullptr, SE_DEBUG_NAME, &luid)) {
        TOKEN_PRIVILEGES tp{};
        tp.PrivilegeCount = 1;
        tp.Privileges[0].Luid = luid;
        tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
        ok = AdjustTokenPrivileges(token, FALSE, &tp, sizeof(tp), nullptr, nullptr)
             && GetLastError() == ERROR_SUCCESS;
    }
    CloseHandle(token);
    return ok;
}

static std::wstring RegReadString(HKEY root, const wchar_t* subkey,
                                  const wchar_t* value) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, subkey, 0, KEY_READ | KEY_WOW64_32KEY, &key) != ERROR_SUCCESS &&
        RegOpenKeyExW(root, subkey, 0, KEY_READ | KEY_WOW64_64KEY, &key) != ERROR_SUCCESS) {
        return L"";
    }
    DWORD type = 0, bytes = 0;
    std::wstring out;
    if (RegQueryValueExW(key, value, nullptr, &type, nullptr, &bytes) == ERROR_SUCCESS &&
        (type == REG_SZ || type == REG_EXPAND_SZ)) {
        out.resize(bytes / sizeof(wchar_t));
        RegQueryValueExW(key, value, nullptr, nullptr,
                         reinterpret_cast<LPBYTE>(out.data()), &bytes);
        while (!out.empty() && out.back() == L'\0') out.pop_back();
    }
    RegCloseKey(key);
    return out;
}

std::wstring FindWXWorkExe() {
    // 企业微信把安装目录写在 HKCU\Software\Tencent\WXWork 下（键名随版本略有差异）。
    for (const wchar_t* val : {L"InstallPath", L"Install", L"Path"}) {
        std::wstring dir = RegReadString(HKEY_CURRENT_USER,
                                         L"Software\\Tencent\\WXWork", val);
        if (!dir.empty()) {
            if (dir.back() != L'\\') dir += L'\\';
            return dir + L"WXWork.exe";
        }
    }
    return L"";
}

DWORD FindProcessByName(const wchar_t* image_name) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    DWORD pid = 0;
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, image_name) == 0) {
                pid = pe.th32ProcessID;
                break;
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return pid;
}

bool InjectDll(HANDLE process, const std::wstring& dll_path) {
    const SIZE_T bytes = (dll_path.size() + 1) * sizeof(wchar_t);
    LPVOID remote = VirtualAllocEx(process, nullptr, bytes,
                                   MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remote) return false;

    bool ok = false;
    if (WriteProcessMemory(process, remote, dll_path.c_str(), bytes, nullptr)) {
        // LoadLibraryW 在 kernel32 里，地址在所有进程一致（同架构）。
        auto k32 = GetModuleHandleW(L"kernel32.dll");
        auto load = reinterpret_cast<LPTHREAD_START_ROUTINE>(
            GetProcAddress(k32, "LoadLibraryW"));
        if (load) {
            HANDLE th = CreateRemoteThread(process, nullptr, 0, load, remote, 0, nullptr);
            if (th) {
                WaitForSingleObject(th, 15000);
                DWORD exit_code = 0;
                GetExitCodeThread(th, &exit_code);  // 非 0 = 远程 HMODULE 低 32 位
                ok = exit_code != 0;
                CloseHandle(th);
            }
        }
    }
    VirtualFreeEx(process, remote, 0, MEM_RELEASE);
    return ok;
}

DWORD LaunchAndInject(const InjectOptions& opt) {
    // 端口/key 通过环境变量传给子进程（它会继承父进程环境块）。
    SetEnvironmentVariableW(L"VWORK_API_PORT",
                            std::to_wstring(opt.api_port).c_str());
    SetEnvironmentVariableW(L"VWORK_MSG_PORT",
                            std::to_wstring(opt.msg_port).c_str());
    if (!opt.key.empty())
        SetEnvironmentVariableW(L"VWORK_KEY", opt.key.c_str());

    std::wstring exe = opt.exe_path.empty() ? FindWXWorkExe() : opt.exe_path;
    if (exe.empty()) return 0;

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};

    // 挂起创建：注入后再 ResumeThread，确保 DLL 在企业微信初始化前就位。
    std::vector<wchar_t> cmdline(exe.begin(), exe.end());
    cmdline.push_back(L'\0');
    if (!CreateProcessW(exe.c_str(), cmdline.data(), nullptr, nullptr, FALSE,
                        CREATE_SUSPENDED, nullptr, nullptr, &si, &pi)) {
        return 0;
    }

    DWORD pid = pi.dwProcessId;
    bool injected = InjectDll(pi.hProcess, opt.dll_path);
    ResumeThread(pi.hThread);

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return injected ? pid : 0;
}

} // namespace vwork
