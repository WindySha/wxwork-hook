# wxwork-hook — 企业微信 PC Hook 框架（Clean-room / 净室实现）

一个**从零实现**的企业微信（WXWork / WeCom PC 客户端）Hook 框架，架构对标本仓库中的
`vworkApi.dll`，但**不是**对其反编译/反虚拟化得来的——那两个 DLL 均使用 **VMProtect**
加壳 + 虚拟化保护，静态无法还原（分析结论见 [`docs/RE_FINDINGS.md`](docs/RE_FINDINGS.md)）。

本框架独立实现同一类能力：

```
inject_tool.exe  ──LoadLibrary 注入──►  WXWork.exe (+ wxwork_hook.dll)
                                              │
                   HTTP 控制接口            ┌─┴─────────────────────────┐
  你的程序 ──POST /api──►  :8989 ───────►  │  命令分发 (type code)      │
                                           │  调用企业微信内部函数      │
  你的程序 ◄─POST /msg──  :9000 ◄───────  │  Hook 收消息并回调         │
                                           └────────────────────────────┘
```

## 它完成了什么 / 还差什么

| 模块 | 状态 | 说明 |
|---|---|---|
| 注入器 `injector/` | ✅ 完整可用 | 纯 Win32：提权、找/起进程、远程线程 LoadLibrary、端口经环境变量传入 |
| HTTP 服务 `/api` | ✅ 完整可用 | cpp-httplib，JSON 请求/响应，按 `type` 分发 |
| 消息回调 `/msg` | ✅ 完整可用 | 后台 HTTP 客户端，把收到的消息 POST 回你的服务 |
| Hook 引擎 `core/hook_engine` | ✅ 完整可用 | MinHook 封装，安装/卸载、原函数转调 |
| 特征码扫描 `pattern_scan` | ✅ 完整可用 | IDA 风格签名 `"48 8B ?? ..."`，运行时定位函数 |
| 命令表 / 协议 `api/` | ✅ 完整可用 | type code 枚举 + 分发骨架 + 统一返回格式 |
| **企业微信内部对接 `wechat/wx_api`** | ⚠️ **需你补偏移** | 发消息/取通讯录/群管理等——需对**目标版本 WXWork.exe** 用 REA 找到函数地址与调用约定后填入 |

> ⚠️ 最后一块是**唯一**依赖目标客户端二进制的部分。
>
> **已对 WeCom 5.0.13.8035 做实测逆向**：安装包已解包，目标 = `WXWork.exe`（286 MB，基本未加壳，
> ImageBase `0x400000`）。全部目标服务的方法区域、少量方法级精确候选 RVA（如
> `PostSendMessageTask2::DoExecute` → `0x3080d20`）、以及该版本的架构结论，见
> [`docs/WXWORK_5.0.13.8035.md`](docs/WXWORK_5.0.13.8035.md) 与
> [`docs/anchors_5.0.13.8035.json`](docs/anchors_5.0.13.8035.json)。
>
> 这些 RVA 是**静态候选**：WeCom 5.x 为「服务/异步任务/protobuf/通知」架构（无同步 `SendText`），
> 每个方法的精确入口、调用约定、protobuf 参数布局必须在 **Windows 上用 IDA/x64dbg 动态核实**后
> 才能填入 `core/wechat/offsets.json`。定位方法见
> [`docs/OFFSET_DISCOVERY.md`](docs/OFFSET_DISCOVERY.md)。

## 目录结构

```
wxwork-hook/
├── CMakeLists.txt            # MSVC x86 构建；FetchContent 拉取三方头文件库
├── injector/                 # inject_tool.exe（命令行注入器）
│   ├── main.cpp
│   └── injector.{h,cpp}
├── core/                     # wxwork_hook.dll（被注入的核心）
│   ├── dllmain.cpp           # DllMain → 引导线程
│   ├── config.{h,cpp}        # 从环境变量读取端口/key
│   ├── hook_engine.{h,cpp}   # MinHook 封装
│   ├── http_server.{h,cpp}   # /api 服务
│   ├── msg_push.{h,cpp}      # /msg 回调客户端
│   ├── api/
│   │   ├── commands.h        # type code 定义
│   │   └── dispatch.{h,cpp}  # type → handler
│   └── wechat/
│       ├── wx_types.h        # 企业微信字符串/结构体编组
│       ├── pattern_scan.{h,cpp}
│       ├── offsets.{h,cpp}   # 偏移加载（json）
│       ├── offsets.json      # 版本化偏移表（示例占位）
│       ├── wx_api.{h,cpp}    # 发消息/通讯录/群…（脚手架）
│       └── wx_hooks.{h,cpp}  # 收消息 Hook → 回调
├── docs/
│   ├── RE_FINDINGS.md        # 对原始二进制的逆向分析结论（REA）
│   ├── PROTOCOL.md           # /api 与 /msg 协议、type code 表
│   └── OFFSET_DISCOVERY.md   # 如何用 REA 找真实偏移
└── examples/
    └── demo.py               # 启动+登录+发消息+收消息 示例
```

## 构建（x86，二选一）

> 企业微信 PC 是 **32 位**进程，DLL 和注入器都必须编成 **x86**。

**A) Windows / MSVC**（生产推荐：ABI 与 WXWork.exe 的 MSVC 函数最匹配）
```powershell
cmake -B build -A Win32
cmake --build build --config Release
# 产物：build/Release/inject_tool.exe, build/Release/wxwork_hook.dll
```

**B) macOS / Linux 交叉编译（MinGW-w64）**（已在 macOS 上实测通过）
```bash
brew install mingw-w64 cmake            # 或 Linux 的包管理器
cmake -B build -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
# 产物：build/wxwork_hook.dll (约 1.6 MB, 静态链接, 仅依赖 KERNEL32/WS2_32/UCRT)
#       build/inject_tool.exe
```
> 交叉编译产物是合法可注入的 Windows DLL；但调用 WXWork.exe 内部 `__thiscall`/`__fastcall`
> 函数时，建议最终用 **MSVC** 复核一遍 ABI 细节。

依赖（CMake FetchContent 自动拉取，均为头文件/小库）：
- [cpp-httplib](https://github.com/yhirose/cpp-httplib) — HTTP 服务/客户端
- [nlohmann/json](https://github.com/nlohmann/json) — JSON
- [MinHook](https://github.com/TsudaKageyu/minhook) — inline hook

## 使用

```powershell
# 1) 先起你自己的 HTTP 服务（收消息），监听 127.0.0.1:9000 /msg
# 2) 注入并拉起企业微信
inject_tool.exe start 8989 --my_port=9000 --exe_path="C:\Program Files (x86)\WXWork\WXWork.exe"
# 3) 向 http://127.0.0.1:8989/api POST {"type":1000} 轮询登录状态，登录后即可调用
```

多开：对不同实例用不同的 `dll_port`（8989 / 8990 / …）。

## 法律与边界

- 本框架用于**互操作性研究、自动化集成与安全研究**，请在你有权操作的账号/环境中使用。
- 未对任何商业产品做破解、脱壳或去虚拟化；净室实现，不含被保护 DLL 的任何代码。
- 请遵守企业微信的服务条款与当地法律；**不要**用于垃圾信息群发、骚扰或任何未授权用途。
