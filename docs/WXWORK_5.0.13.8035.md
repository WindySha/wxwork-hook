# WXWork.exe 5.0.13.8035 — 逆向数据集（REA + 静态分析）

本文件是对 `WeCom_5.0.13.8035.exe` 安装包内 `WXWork.exe` 的静态逆向结果：目标识别、
架构、以及用于定位内部函数的**真实锚点与候选偏移**。所有 RVA 均为相对主模块基址的偏移
（IDA 里地址 = `0x400000 + RVA`，因为 ImageBase = `0x400000`）。

> ⚠️ 置信度声明：下列函数 RVA 是**静态候选**（由「源码路径/方法名字符串 → 交叉引用 →
> 回溯函数序言」自动得出）。它们指向**正确的类/方法区域**，但**具体某方法的精确入口、
> 调用约定、参数（protobuf/结构体）布局必须在 Windows 上用 IDA/x64dbg 动态核实**后才能
> 调用。本机是 macOS，无法运行/验证，故不把它们当作「已验证」。

## 1. 目标识别

| 项 | 值 |
|---|---|
| 文件 | `WXWork.exe`（NSIS 安装包内，根目录） |
| 版本 | 5.0.13.8035 |
| 架构 | PE32 **x86**（32 位） |
| 解包后大小 | 286,198,552 字节 |
| SHA-256 | `04bcfc37e1f6a2b4e8fefd266ad6eafe0944ce9f7fe9b1dda05396cafc9f9c8b` |
| ImageBase | `0x400000` |
| PDB | `C:\devops\data\p-4cac2a639a564afd8880a9f68c8119a5\win\out\Release\WXWork.pdb` |
| 保护 | **几乎无**。`.text` = 178 MB 真实代码（raw 存在）；`.vmp0` 仅 **1440 字节**（疑为授权/反调试小桩），非整体虚拟化 |
| 其他 | 静态链接 **Microsoft Detours**（`.detourc`/`.detourd` 节）；导出表 587 项全是 boost/tinyxml2/Gdiplus 库符号，无业务函数 |

节表：

```
.text    vad=0x00001000 vsz=0x0b2c00f8  (178 MB 代码)
.rdata   vad=0x0b2c2000 vsz=0x0259711c  (38 MB 只读，字符串在此)
.data    vad=0x0d85a000 vsz=0x02b1fa68
.vmp0    vad=0x103c3000 vsz=0x000005a0  (1440 字节 VMProtect 小桩)
.reloc   vad=0x103c4000 vsz=0x00e8b790
.rsrc    vad=0x11250000 vsz=0x00021873
```

## 2. 架构（关键！与老版微信不同）

WeCom 5.x 把**全部业务逻辑静态编进 WXWork.exe**（无独立业务 DLL；`ilink2.dll`=网络长连接、
`SSOPlatform.dll`=登录、`tencent.mm.pbc.dll`=protobuf、其余是媒体/渲染库）。

内部是**面向服务 + 异步任务 + protobuf + 通知(观察者)** 的架构：

- **服务层**：`logic/internal/*_service_impl.cpp`（`MessageServiceImpl`、`UserServiceImpl`、
  `ConversationServiceImpl`、`LoginServiceImpl`、`OutContactsServiceImpl` …）。约 28,324 个
  RTTI 类，海量 `*Req`/`*Rsp`（protobuf）、`*Task`、`*CommandHandler`。
- **发送**：不是同步 `SendText()`，而是**任务流水线**：
  `PreSendMessageTask2` → `PostSendMessageTask2::DoExecute` →
  `PostSendMessageTask2::SendMessagerequest_package`（构造 protobuf 包 → 走 ilink2 网络）。
  图片/文件走 `SendAppMsgTask`（含 `UploadFileFinish`）。
- **接收/事件**：观察者模式，收到消息后 post 一个 `NOTIFICATION_*` 通知。相关事件名：
  `NOTIFICATION_ADD_MSG`、`NOTIFICATION_MSG_UPDATE`、
  `NOTIFICATION_PUSH_RECEIVE_CONVERSATION_MESSAGE`、`NOTIFICATION_SYNCED_NEW_VALID_MSGS`、
  `NOTIFICATION_SYNCED_VALID_MSG`、`NOTIFICATION_PUSH_RECEIVE_PC_LOGIN_SUCCESS`、
  `NOTIFICATION_PROFILE_IO_DATA_LOGINED`（登录完成）等。
- **联系人/用户**：`UserServiceImpl` + `QueryUserInfosTask` + `GetRecentContactsHandler`/
  `SearchContactsHandler`（`AssignGetContactsResult`）；外部联系人在 `OutContactsServiceImpl`。

**对 hook 工具的影响**：
- 收消息/收事件 → **优先 hook 通知分发**（抓 `NOTIFICATION_ADD_MSG` 等），一处 hook 覆盖面最大；
  或 hook 消息落库函数。比抓某个 recv 函数更稳。
- 发消息 → 需定位 `MessageServiceImpl` 的高层发送入口或 `PostSendMessageTask2`，并**复刻其
  protobuf 参数构造**。这是本版本最难的部分，必须动态调试确认。不存在「一个 char* 参数的
  SendText」。

## 3. 已解析锚点与候选偏移（真实数据）

### 3.1 服务入口（源码路径字符串 → 该类方法簇）

每个服务的 `*_service_impl.cpp` 路径串被其所有方法的日志引用。在 IDA 里对**锚点字符串**
下交叉引用，即可得到该服务的全部方法。下表给出锚点串与我静态回溯到的**候选方法入口 RVA
区间**（每个区间内是该服务的多个方法）。

| 服务 | 锚点字符串（在 WXWork.exe 中搜此串） | 候选方法入口 RVA 区间 | 方法数 |
|---|---|---|---|
| 登录 LoginServiceImpl | `...\logic\internal\login_service_impl.cpp` | `0x9a78640` … `0x9a80ee0` | 18 |
| 消息 MessageServiceImpl | `...\logic\internal\message_service_impl.cpp` | `0x9b98170` … `0x9baac60` | 40 |
| 发消息 SendMessageManager | `...\logic\internal\message\send_message_manager.cpp` | `0x9b6e2c0` … `0x9b718e0` | 6 |
| 读消息 MessageLoadServiceImpl | `...\logic\internal\message_load_service_impl.cpp` | `0x31c4280` … `0x31cd670` | 24 |
| 会话 ConversationServiceImpl | `...\logic\internal\conversation_service_impl.cpp` | `0x9732820` … `0x978fdb0` | 33 |
| 用户 UserServiceImpl | `...\logic\internal\user_service_impl.cpp` | `0x9e17ed0` … `0x9e619b0` | 38 |
| 外部联系人 OutContactsServiceImpl | `...\logic\internal\out_contacts_service_impl.cpp` | `0x3229510` … `0x3232660` | 32 |
| 群 GroupP2PServiceImpl | `...\logic\internal\groupp2p_service_impl.cpp` | `0x99df660` … `0x99e5c30` | 14 |

（完整 RVA 清单见本仓库 `docs/anchors_5.0.13.8035.json`。）

### 3.2 方法级精确候选（方法名日志串直接命中该方法）

| 方法 | 候选入口 RVA | 日志锚点串 |
|---|---|---|
| `PostSendMessageTask2::DoExecute`（发送核心） | **`0x3080d20`** | `[PostSendMessageTask2::DoExecute] retry init security sdk` |
| `QueryUserInfosTask::GetUserInfoFinished`（取用户信息） | **`0x9df20c0`** | `QueryUserInfosTask::GetUserInfoFinished deleted_user_ids id:` |
| `GetRecentContactsHandler::AssignGetContactsResult`（最近联系人） | **`0x84712b0`** | `[GetRecentContactsHandler::AssignGetContactsResult] ignore t` |

函数序言统一为 MSVC + SEH：`66 90 55 8B EC 6A FF 68 <SEH> ...`（`xchg ax,ax; push ebp;
mov ebp,esp; push -1; push <handler>`）。

## 4. 在 Windows 上收尾（把候选变成可用偏移）

1. IDA/Ghidra 载入该 `WXWork.exe`（SHA 见上，务必同一文件）。
2. 对 §3 的**锚点字符串**（`Alt+T` 文本搜索）→ 看交叉引用（`X`）→ 进入对应方法。
3. F5 反编译，确认：参数个数/类型、调用约定（多为 `__thiscall`，`ecx`=this=某 Service/Task
   单例）、字符串参数的内部结构体布局（填到 `core/wechat/wx_types.h`）。
4. 发送路径还需读懂 protobuf 请求的字段构造（对照 `*Req` 类）。
5. x64dbg 附加运行中的 WXWork，在候选 RVA（`基址+RVA`）下断，手动操作一次验证命中与参数。
6. 确认后把 RVA 或特征码写入 `core/wechat/offsets.json`。

## 5. 诚实边界

- 静态已能：锁定目标、架构、全部目标服务的方法区域、少量方法的精确候选入口。
- 静态**不能可靠给出**的（需 Windows + IDA + 动态验证）：每个方法的精确参数 ABI、
  protobuf/内部字符串结构体布局、以及「发送」所需的完整参数构造。178 MB 代码无法在本机
  做全量反编译，且无法运行校验——凭空写死偏移只会让 WXWork 崩溃，故不编造。

---

## 6. 本轮静态核实追加（2026-12-06，纯只读字节分析）

对**同一** `WXWork.exe`（重新从安装包解出，SHA-256 再次确认 `04bcfc37…`、PE32/x86、ImageBase
`0x400000`）做了一轮只读字节级核实（REA 的反编译 provider 本机未配置，故用自写 PE 解析脚本，
方法同 §4：日志串 → `push imm32`(0x68) 交叉引用 → 向前找 `CC` 填充边界回溯函数首）。

**方法已自洽验证**：用 `[PostSendMessageTask2::DoExecute] retry init security sdk` 锚点回溯，得到
的函数首 == `0x3080d20`，与 §3.2 候选一致。

### 6.1 已核实为“真实函数入口”的 RVA（入口确认，调用约定由序言/相邻 `ret N` 推断）

所有入口统一特征：前方 `CC` 填充边界 + MSVC `/GS`+SEH 序言
`66 90 55 8B EC 6A FF 68 <handler> 64 A1 00 00 00 00 50 81 EC <frame> A1 80 44 CA 0D(=__security_cookie 0x0DCA4480) 33 C5 89 45 F0 …`。

| 符号 | RVA | VA(基址0x400000) | 调用约定 | 清栈 | 角色 / 建议用途 |
|---|---|---|---|---|---|
| **`ilink OnRecvMsg` handler**（新） | `0x77c100` | `0xb7c100` | `__thiscall` | `ret 8`（this+2 栈参） | ★收消息 Hook 首选点 |
| **`ConversationService::SendMessage`**（新） | `0x2935120` | `0x2d35120` | `__thiscall` | `ret 0x10`（this+16B 参） | 高层发送锚点 |
| `PostSendMessageTask2::DoExecute` | `0x3080d20` | `0x3480d20` | `__thiscall` | 大函数 | 底层发送执行器 |
| `QueryUserInfosTask::GetUserInfoFinished` | `0x9df20c0` | `0xa1f20c0` | `__thiscall` | — | 取用户信息回调 |
| `GetRecentContactsHandler::AssignGetContactsResult` | `0x84712b0` | `0x88712b0` | `__thiscall` | `ret 4`（this+1 栈参，相邻函数尾 `5E 5D C2 04 00` 佐证） | 联系人结果回调 |

- **收消息新锚点**：`ilink OnRecvMsg SingleMsg recordType:` 与 `… MultiMsg recordType:` 两个日志串
  **由同一函数 `0x77c100` 引用**。该函数入口 `6A 08 68 D8 01 00 00 B8 <h> E8 __SEH_prolog4 … 89 4D 80(=mov [ebp-0x80],ecx)`
  为 frameless-SEH + `this` 入 ecx，`ret 8`（this + 2 栈参）。是收消息 Hook 的可靠落点。
- **发送新锚点**：`[Win] [ConversationService::SendMessage] conversation nullptr` 回溯到 `0x2935120`，
  `ret 0x10`（this + 16 字节栈参）；比底层 `PostSendMessageTask2` 更靠近“按会话发消息”的语义层。

### 6.2 对 §2 收消息提示的更正

`NOTIFICATION_*` 名字在 `.rdata` 里是**首尾相连、彼此无 null 终止**的一整块
（`NOTIFICATION_ADD_MSG``NOTIFICATION_ADMIN_CHANGE`…，起始 VA `0xc6499c8`）——即**按枚举索引的
名字表（ptr+len 引用，主要用于日志）**，分发走**枚举值**而非字符串匹配。因此“对通知名字符串下
xref 找分发函数”不可行；收消息请改用上面 `0x77c100`（`ilink OnRecvMsg`）这类**方法名日志串**锚定的
处理函数。

### 6.3 仍属动态（Windows + x64dbg）才能定的

- 上述函数**参数的具体语义**（哪个参数/字段是消息记录、会话 id、内容）。
- 收消息对象 / 联系人节点 / `WxString` 的**精确字段偏移与布局**（填 `wx_hooks.cpp::ParseMessage`
  与 `wx_types.h`）。
- 发送所需的 **protobuf / conversation 对象构造**。
- 运行时**模块实际基址**（ASLR）：断点地址 = `GetModuleHandle("WXWork.exe") + RVA`，不要假设 `0x400000`。

> 落地步骤见 [`RUNTIME_TEST_RUNBOOK.md`](RUNTIME_TEST_RUNBOOK.md)。已核实条目同时写入
> `core/wechat/offsets.json` 的 `verified_static_entries`（与仍为 0 的 `functions` 分开，避免误当作可直接调用）。
