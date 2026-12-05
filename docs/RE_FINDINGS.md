# 逆向分析结论（REA）

对本仓库 `社区版/` 与 `专业版/` 下二进制的静态分析结论。工具：REA（PE 解析、导入表、
熵分析）+ 只读 PE 头解析。**未**运行、未脱壳、未对任何商业产品做去保护处理。

## 1. 文件清单与结论

| 文件 | 架构 | 语言/工具链 | 保护 | 可静态逆向 |
|---|---|---|---|---|
| `专业版/vworkApi.dll` (5.19 MB) | PE32 x86 | **Rust** | **VMProtect** | 否 |
| `社区版/vworkApi.dll` (5.56 MB) | PE32 x86 | **C++ / MSVC**（含 `.msvcjmc`） | **VMProtect** | 否 |
| `inject_tool.exe` (两版) | PE32 x86 | C++ / MSVC | 无 | 是 |
| `注入工具(图形界面版).exe` | PE32 x86 | （未细查） | （未细查） | 多半可 |

SHA-256：
- 专业版 DLL：`427444db808dc600c4ab349685320d959a419856a2e9b49b941f26561a3602ef`
- 专业版 injector：`ee4c8ea8d8c3a7d527b5b96a99c132de5be7d474ef1a2db85838c11569128113`

## 2. 两个 DLL 都被 VMProtect 保护

节表证据（专业版）：

```
name      vaddr      vsize      raw_off    raw_sz     entropy
.text     0x00001000 0x00358763 0x00000000 0x00000000  0.0000   ← 原始代码段 raw 大小=0（被抽空）
.rdata    0x0035a000 0x000d4772 0x00000000 0x00000000  0.0000
.data     0x0042f000 0x000138ec 0x00000000 0x00000000  0.0000
.vmp0     0x00443000 0x00195c23 0x00000000 0x00000000  0.0000   ← VMProtect 节
.vmp1     0x005d9000 0x004f1470 0x00000400 0x004f1600  7.9440   ← 加密/虚拟化载荷（熵≈8）
.reloc    0x00acb000 ...
.rsrc     0x00acc000 ...
AddressOfEntryPoint = 0x7fa9af （落在 .vmp 区）
```

- 全文件熵 **7.94/8.0** → 几乎全是加密/压缩数据。
- `.text/.rdata/.data` 的 **raw size 全为 0**：原始内容被 VMProtect 搬走并加密，仅运行时在内存解密。
- `.vmp0/.vmp1` + 入口点落在 VM 区 = VMProtect 典型特征（壳 + 关键函数虚拟化）。
- 社区版同构（`.vmp0/.vmp1`，熵 7.93，入口 0xe9bbc2 在 VM 区）。

**结论：无法静态还原其 Hook 逻辑与完整 type 码表。** 原始代码只在运行时（Windows 上
`WXWork.exe` 进程内）解密，且关键函数被转成自定义 VM 字节码。要还原须：Windows 动态
脱壳（x64dbg/Scylla dump）+ VMProtect 去虚拟化——属研究级工作量，且对象是受保护的
商业产品。

## 3. 专业版 DLL = Rust（由导入表指纹判定）

导入表（22 项，10 个 DLL）里具辨识度的组合：

- `bcrypt.dll!BCryptGenRandom` — Rust `std` 的 RNG 来源
- `dbghelp.dll!SymFromAddr` — Rust panic backtrace 符号化
- `USER32!GetProcessWindowStation` + `GetUserObjectInformationW` — Rust std 判断 stdout
- `WS2_32` + `WLDAP32` + `Normaliz` + `CRYPT32` — 一个 HTTP 客户端栈（reqwest/hyper +
  系统 TLS），与 README 所述「REST/HTTP」吻合
- `imphash = 972dcd82949362bea7997382164eb9c0`

社区版 DLL 带 `.msvcjmc` 节（MSVC「Just My Code」），为 **C++/MSVC**。两版实现语言不同
但架构一致——说明专业版做过一次 Rust 重写。

## 4. 注入机制（由 `inject_tool.exe` 完整还原）

该 EXE 未加壳，导入表 + 字符串即可还原全流程：

- 提权：`OpenProcessToken` / `LookupPrivilegeValueW` / `AdjustTokenPrivileges` → 开 `SeDebugPrivilege`
- 定位企业微信：`CreateToolhelp32Snapshot` / `Process32FirstW/NextW`（找进程）或
  `RegOpenKeyExW` / `RegQueryValueExW`（读 `HKCU\Software\Tencent\WXWork` 找安装路径）
- 拉起 / 附着：`CreateProcessW`（可挂起）
- 注入：`VirtualAllocEx` → `WriteProcessMemory` → `CreateRemoteThread(LoadLibraryA/W)`（经典
  LoadLibrary 注入）
- 传参给 DLL：`SetEnvironmentVariableW`（端口经环境变量传入，子进程继承）
- 收尾：`ResumeThread` / `WaitForSingleObject`

字符串佐证：
- PDB：`C:\Users\Administrator\Desktop\inject_tool\Release\inject_tool.pdb`
- 命令行参数：`start`、`--my_port`、`--exe_path`、以及**文档未提及的 `--key`**（疑为
  专业版授权 key）
- `\vworkApi.dll`（拼接 DLL 路径）、默认回调端口 `9000`

## 5. 运行时架构（README + demo.py + 二进制 综合）

- 控制接口：`POST http://127.0.0.1:<dll_port>/api`，JSON `{ "type": <int>, ... }`
- 消息回调：收到消息后 `POST http://127.0.0.1:<my_port>/msg`
- 已知 type：`1000`=登录状态、`1002`=个人信息、`3000`=发文本（其余在受保护代码里）
- 多开：不同实例用不同 `dll_port`

> 本框架（`wxwork-hook/`）即据此架构做的净室实现，不含上述受保护 DLL 的任何代码。

## 6. 企业微信客户端本体分析（WeCom_5.0.13.8035.exe）

用户提供了企业微信安装包。结论与 `vworkApi.dll` 相反——**客户端本体基本未加壳，可分析**。

- 安装包是 **NSIS** 自解压（644 MB），用 7-Zip 解出。业务主体是根目录的 **`WXWork.exe`**
  （解包后 **286 MB**），其余为支持库（`ilink2.dll` 网络、`SSOPlatform.dll` 登录、
  `tencent.mm.pbc.dll` protobuf、媒体/渲染库），**无独立业务 DLL**——逻辑全静态编进 WXWork.exe。
- WXWork.exe：PE32 x86，ImageBase `0x400000`，SHA-256
  `04bcfc37e1f6a2b4e8fefd266ad6eafe0944ce9f7fe9b1dda05396cafc9f9c8b`，
  PDB `...\win\out\Release\WXWork.pdb`。`.text` = 178 MB 真实代码；`.vmp0` 仅 1440 字节
  小桩（非整体虚拟化）。静态链接 Microsoft Detours。字符串完整可读，RTTI 类 ~28,324 个。
- 架构：服务(`*_service_impl`) + 异步任务(`*Task`) + protobuf(`*Req`/`*Rsp`) + 通知(观察者,
  `NOTIFICATION_*`)。发送 = `PreSendMessageTask2`→`PostSendMessageTask2`→protobuf→ilink2，
  **非**同步 `SendText`；收消息/登录等走 `NOTIFICATION_ADD_MSG` /
  `NOTIFICATION_PROFILE_IO_DATA_LOGINED` 等通知。
- 已静态定位到全部目标服务的方法区域与少量方法级精确候选 RVA（如
  `PostSendMessageTask2::DoExecute` → RVA `0x3080d20`）。
  完整数据见 [`WXWORK_5.0.13.8035.md`](WXWORK_5.0.13.8035.md) 与
  [`anchors_5.0.13.8035.json`](anchors_5.0.13.8035.json)。
- 方法：源码路径/方法名字符串 → 交叉引用(搜 4 字节 `ImageBase+RVA`) → 回溯 `CC CC` 填充与
  MSVC 序言 `66 90 55 8B EC 6A FF 68` 定位函数首。脚本见会话记录（纯只读字节分析，未运行目标）。

> 边界：精确的每方法参数 ABI、protobuf/内部字符串结构体布局、发送所需的参数构造，需在
> Windows 上用 IDA + x64dbg 动态核实（本机 macOS 无法运行校验）。不编造偏移。
