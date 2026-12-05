# 运行时验证 Runbook —— 在真·x86 Windows 上验证 wxwork-hook

> 适用目标：**WXWork.exe 5.0.13.8035**，SHA-256
> `04bcfc37e1f6a2b4e8fefd266ad6eafe0944ce9f7fe9b1dda05396cafc9f9c8b`，PE32/x86，ImageBase `0x400000`。
> 下文 RVA 均来自 `core/wechat/offsets.json → verified_static_entries`（已静态核实为真实函数入口）。
>
> **为什么要真机**：WeCom 是 32 位 x86 进程，MinHook 是内联改写 x86 机器码。Apple Silicon 上的
> Windows-ARM 虚拟机用 x86 模拟层跑它，对内联 hook 不是忠实测试台（可能误报/漏报）。请用
> **原生 x86/x64 Windows**（物理机，或 Intel/AMD 上的 Hyper-V/VMware 虚拟机，或云 Windows）。

---

## 阶段 0 — 环境与一致性

1. 一台 **原生 x86_64 Windows 10/11**。
2. 安装 **同一版本** WeCom 5.0.13.8035。安装后校验主程序与分析对象一致：
   ```powershell
   Get-FileHash "C:\Program Files (x86)\WXWork\WXWork.exe" -Algorithm SHA256
   # 期望: 04BCFC37E1F6A2B4E8FEFD266AD6EAFE0944CE9F7FE9B1DDA05396CAFC9F9C8B
   ```
   若哈希不同，说明客户端自动升级过 → 本 runbook 的 RVA **不适用**，需对新 WXWork.exe 重跑
   `docs/OFFSET_DISCOVERY.md`。可在安装后关闭自动更新或断网保版本。
3. 准备**两个企业微信账号**（A=受控登录账号，B=对发账号），用于收/发消息验证。
4. 工具：[x64dbg](https://x64dbg.com/)（用 **x32dbg**，因目标是 32 位）、可选 Python3（跑 `examples/demo.py`）。

---

## 阶段 1 — 构建（二选一；生产用 MSVC）

**A) MSVC（推荐，ABI 与 WXWork 的 `__thiscall` 最匹配）**
```powershell
cmake -B build -A Win32
cmake --build build --config Release
# 产物: build\Release\inject_tool.exe, build\Release\wxwork_hook.dll
```

**B) MinGW 交叉编译**（已在 macOS M4 上实测 `cmake --build` 退出码 0，产物为 PE32/i386）
```bash
cmake -B build -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
```
> ⚠️ MinGW 对“自由函数指针上的 `__thiscall`”ABI 与 MSVC 不完全等价。调用 WXWork 内部
> `__thiscall` 函数、或承接 `ret N` 的 hook 时，**最终请用 MSVC 产物复核**。

把 `inject_tool.exe` 与 `wxwork_hook.dll` 放同一目录。

---

## 阶段 2 — 冒烟测试：框架“管道层”是否通（不依赖任何偏移）

这一步验证注入 / HTTP / 回调骨架，**与 WeCom 内部偏移无关**，应当完全通过。

1. 先起一个本地收消息服务（监听 `127.0.0.1:9000` 的 `POST /msg`），或直接用 `examples/demo.py`。
2. 注入并拉起企业微信（**管理员身份**运行 cmd 以便提权 SeDebugPrivilege）：
   ```powershell
   inject_tool.exe start 8989 --my_port=9000 --exe_path="C:\Program Files (x86)\WXWork\WXWork.exe"
   ```
   预期输出：`[+] 已注入，WXWork.exe PID = …`。
3. 健康检查与分发：
   ```powershell
   curl http://127.0.0.1:8989/ping
   # 期望 {"code":0,"msg":"pong"}
   curl -X POST http://127.0.0.1:8989/api -d "{\"type\":1000}"
   # 期望 {"code":0,...}; 因 get_login_status 偏移为 0, data 会带 note:"...返回占位 0"
   ```
   ✅ 到这里能通 = 注入、远程 LoadLibrary、/api 服务、JSON 分发、/msg 线程都正常。
   ❌ 常见坑：
   - 注入失败 → 用管理员；确认 DLL/EXE 同为 32 位；杀软拦截远程线程需放行。
   - `/ping` 不通 → 端口被占（换 `dll_port`）；或 DLL 内 `listen` 失败即自卸载（见代码注释）。

---

## 阶段 3 — 用 x32dbg 验证“各 hook 点是否准确无误”

目标：证明 `verified_static_entries` 里的 RVA 在**运行时**确实是对应功能的函数，且调用约定符合静态结论。

1. x32dbg **附加**到运行中的 WXWork.exe。
2. 取模块实际基址（**有 ASLR，别用 0x400000**）：命令行区输入
   ```
   bp GetModuleHandleA        ; 或在“符号”里看 WXWork 模块基址 base
   ```
   记基址为 `base`。断点地址 = `base + RVA`。
3. 逐个下断并触发对应动作，确认命中与寄存器：

   | 验证项 | 断点 = base + | 触发动作 | 命中时检查 |
   |---|---|---|---|
   | 收消息 `ilink OnRecvMsg` | `0x77c100` | 让 B 给 A 发一条消息 | `ecx`=this；栈上 2 个参数(`[esp+4]`,`[esp+8]`)；步过看哪个指向消息记录 |
   | 高层发送 `ConversationService::SendMessage` | `0x2935120` | 从 A 的界面手动发一条 | `ecx`=会话/服务对象；栈 16 字节=4 参 |
   | 底层发送 `PostSendMessageTask2::DoExecute` | `0x3080d20` | 同上 | 观察 protobuf 请求包构造 |
   | 取用户信息回调 | `0x9df20c0` | 打开某人资料 | 结果结构体指针 |
   | 最近联系人回调 | `0x84712b0` | 打开通讯录/最近会话 | `ecx`=handler；栈参=结果容器 |

   ✅ 命中且寄存器/栈符合上表 = 该 hook 点**准确**。
   ❌ 不命中 = 该功能在本版本走了别的路径 → 回 `OFFSET_DISCOVERY.md` 换锚点重找。

---

## 阶段 4 — 打通“收消息 Hook”（最有价值、可端到端验证的一环）

静态已确认 `0x77c100` 是收消息处理函数、`__thiscall`、`ret 8`（this + 2 栈参）。要让框架的
`/msg` 回调真正触发，需把 `wx_hooks.cpp` 的承接签名改成 **2 参 + ret 8**（当前骨架是 0 参，直接启用会栈失衡崩溃）：

```cpp
// wx_hooks.cpp —— 匹配 0x77c100 的 __thiscall(this, a1, a2), ret 8
using FnRecv = void(__fastcall*)(void* ecx, void* edx, void* a1, void* a2);
static FnRecv g_orig_recv = nullptr;

static void __fastcall DetourRecv(void* self, void* edx, void* a1, void* a2) {
    try {
        json m;
        m["this"] = (uintptr_t)self;
        m["a1"]   = (uintptr_t)a1;   // 阶段3 中用 x32dbg 确认 a1/a2 哪个是消息记录
        m["a2"]   = (uintptr_t)a2;
        // TODO(动态): 定位消息记录结构体后, 按字段偏移读 sender/room_id/content/type
        PushMessage(m.dump());
    } catch (...) {}
    if (g_orig_recv) g_orig_recv(self, edx, a1, a2);   // 原样转调, ret 8 自洽
}
```
然后在 `offsets.json` 把 `functions.recv_msg_handler.rva` 设为 `"0x77c100"`（先在阶段 3 确认命中后再设）。

验证：重编译 → 重新注入 → B 给 A 发消息 → 你的 `:9000 /msg` 应收到一条带 `this/a1/a2` 的 JSON。
拿到后在 x32dbg 里跟 `a1`/`a2` 指向的内存，确定 sender/content 字段偏移，回填 `ParseMessage`。

---

## 阶段 5 — 打通“发送 / 通讯录 / 群”（最难，纯动态）

本版本没有“一个 char* 参数的 SendText”。发送是**服务层 + 异步任务 + protobuf**。路线：

1. 在 `ConversationService::SendMessage`(`0x2935120`) 下断，手动发一条文本，记录：
   - `ecx`（会话服务/会话对象）从哪个单例/管理器拿到 → 填 `get_msg_mgr` 类入口；
   - 4 个栈参分别是什么（会话 id？消息体对象？类型？）；内部字符串结构体布局 → 填 `wx_types.h`。
2. 跟进到 `PostSendMessageTask2`(`0x3080d20` / `…SendMessagerequest_package`) 看 protobuf 字段构造。
3. 用 RTTI 类名辅助理解结构（如 `.?AVSendTextMessageAppInfoItem@model@wework@@`，命名空间 `wework::model`）。
4. 能稳定复现“构造参数并调用”后，再在 `wx_api.cpp::SendText` 里按真实 ABI 实现，并把入口填 `offsets.json`。

通讯录/群同理：在 `0x84712b0`(最近联系人)、`UserServiceImpl`/`OutContactsServiceImpl`/`GroupP2PServiceImpl`
区域（见 `offsets.json → research_candidates`）下断，读结果容器布局后实现遍历。

---

## 阶段 6 — 回归与结论

- [ ] 阶段 2 全绿：注入 + /ping + /api 分发 + /msg 线程。
- [ ] 阶段 3：5 个已核实 RVA 全部命中且寄存器/栈符合静态结论。
- [ ] 阶段 4：收消息 `/msg` 回调端到端触发。
- [ ] 阶段 5：至少 `SendText` 端到端发出（标志“可直接使用”的核心能力）。

> 现状小结：**管道层**（注入/HTTP/回调/Hook 引擎/特征码/分发）静态审阅无致命 bug、交叉编译通过；
> **5 个内部函数入口**已静态核实（含收/发两个新锚点）；**运行时命中与参数 ABI / 结构体布局 / 发送参数构造**
> 需按本 runbook 在真机动态收尾。完成阶段 4 即可用于收消息自动化；阶段 5 完成即具备发消息能力。
