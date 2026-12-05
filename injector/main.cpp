// main.cpp —— inject_tool.exe 命令行入口
//
// 用法（与原工具保持一致）：
//   inject_tool.exe start <dll_port> [--my_port=N] [--key=K] [--exe_path=P]
//
// 例：
//   inject_tool.exe start 8989 --my_port=9000
//   inject_tool.exe start 8990 --my_port=9001 --exe_path="C:\WXWork\WXWork.exe"
#include "injector.h"

#include <cstdio>
#include <string>
#include <windows.h>

using vwork::InjectOptions;

static std::wstring Utf8ToW(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}

// wxwork_hook.dll 默认与注入器同目录。
static std::wstring DefaultDllPath() {
    wchar_t buf[MAX_PATH]{};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    std::wstring p = buf;
    size_t slash = p.find_last_of(L"\\/");
    if (slash != std::wstring::npos) p.resize(slash + 1);
    return p + L"wxwork_hook.dll";
}

static bool StartsWith(const std::wstring& s, const wchar_t* pfx) {
    return s.rfind(pfx, 0) == 0;
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 3 || _wcsicmp(argv[1], L"start") != 0) {
        wprintf(L"Usage: inject_tool.exe start <dll_port> "
                L"[--my_port=N] [--key=K] [--exe_path=P]\n");
        return 1;
    }

    InjectOptions opt;
    opt.dll_path = DefaultDllPath();
    opt.api_port = (unsigned short)_wtoi(argv[2]);
    opt.msg_port = 9000;

    for (int i = 3; i < argc; ++i) {
        std::wstring a = argv[i];
        if (StartsWith(a, L"--my_port="))  opt.msg_port = (unsigned short)_wtoi(a.c_str() + 10);
        else if (StartsWith(a, L"--key="))      opt.key      = a.substr(6);
        else if (StartsWith(a, L"--exe_path=")) opt.exe_path = a.substr(11);
    }

    if (!vwork::EnableDebugPrivilege()) {
        wprintf(L"[!] SeDebugPrivilege 提权失败，请以管理员身份运行。\n");
        // 继续尝试 —— 同用户同完整性级别时可能仍可注入。
    }

    wprintf(L"[*] dll      = %ls\n", opt.dll_path.c_str());
    wprintf(L"[*] api_port = %hu, msg_port = %hu\n", opt.api_port, opt.msg_port);

    DWORD pid = vwork::LaunchAndInject(opt);
    if (pid == 0) {
        wprintf(L"[!] 注入失败：找不到 WXWork.exe 或远程 LoadLibrary 失败。\n"
                L"    试试用 --exe_path 指定企业微信完整路径。\n");
        return 2;
    }
    wprintf(L"[+] 已注入，WXWork.exe PID = %lu\n", pid);
    wprintf(L"[+] 现在可向 http://127.0.0.1:%hu/api 发送请求。\n", opt.api_port);
    return 0;
}
