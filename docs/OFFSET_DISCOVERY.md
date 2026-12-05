# 用 REA 定位企业微信内部函数偏移

这是把框架跑通的**唯一**需要你做的事：对你那一版 `WXWork.exe`（及其周边 DLL）找到
要 Hook/调用的内部函数地址，填进 `core/wechat/offsets.json`。

> 本仓库不含 `WXWork.exe`；且企业微信客户端本体**未加壳**（和 `vworkApi.dll` 不同），
> 可以正常静态/动态分析。下面是流程。

## 0. 准备

- 安装目标版本企业微信（如 `5.0.12.6018`），记下主模块：通常是 `WXWork.exe`，但很多
  业务函数在它加载的子 DLL 里（如 `WeChatWin.dll` 之于微信；企业微信类似，用下一步确认）。
- 企业微信是 **32 位**；框架、注入器都编 x86。

## 1. 用 REA 打开，建立总览

```
open_binary(path="…/WXWork.exe")          # 以及可疑的业务 DLL
inspect_pe_imports / list_segments        # 看节与导入
binary_overview / list_strings            # 需要反编译器 provider（Ghidra/IDA/Hopper）
```

> REA 的反编译/反汇编类工具需要配置一个 provider：设 `GHIDRA_INSTALL_DIR`
> 指向 Ghidra 12.x，或配置 IDA/Hopper/Kuna。只做 PE 解析/熵/字节搜索则不需要。

## 2. 用字符串锚点定位函数（最快）

企业微信里有大量可读字符串：UI 文案、日志格式串、CGI 路径、错误码名。方法：

1. `search_strings(pattern="…")` 找一个与目标功能强相关的串，例如发消息相关的
   `SendMsg` / `MsgService` / `AddSendMsg`，或日志里的函数名。
2. `find_xrefs_to_name` / `xrefs` 找引用该串的函数——那往往就是目标或其近邻。
3. `procedure_pseudo_code` / `procedure_assembly` 读伪代码确认，`procedure_callers`/
   `procedure_callees` 顺藤摸瓜。
4. `procedure_address` 拿到函数入口 → 减去模块基址得到 **RVA**，填 `offsets.json` 的 `rva`。

## 3. 生成「耐升级」的特征码（推荐）

RVA 每次升级都会变；更稳的是对函数开头生成**特征码**：

1. `read_function_instructions` / `read_bytes` 读函数开头 16~32 字节。
2. 把**会随重编译变化的字节**（相对地址、绝对地址的低位）替换成 `?`，保留稳定的
   opcode/寄存器编码。例如：

   ```
   原始:  55 8B EC 83 E4 F8 81 EC A4 00 00 00 A1 10 2F 7A 10
   特征:  55 8B EC 83 E4 ?? 81 EC ?? ?? ?? ?? A1
   ```
3. 填到 `offsets.json` 对应项的 `pattern`。运行时 `PatternScan` 会在模块里扫它。
4. 若命中点不是函数首（比如你锚的是函数中间一条 `call`），用 `adjust` 偏移修正；
   若命中的是 `call rel32` 且你要的是**被调用的函数**，设 `rel_call: true`。

## 4. 确定调用约定与参数结构体

这是最需要细心的一步，直接决定 `wx_api.cpp` 里 typedef 怎么写：

- 看函数开头是否 `ecx` 当 this（`mov ...，ecx` 保存）→ `__thiscall`。
- 看参数怎么压栈 / 用 `ecx`,`edx` → `__fastcall` / `__stdcall` / `__cdecl`。
- 字符串参数几乎都是**内部 String 结构体指针**，不是 `char*`。用调试器在函数入口下断，
  看传入指针指向的内存布局（`{ptr,len,cap}`？UTF-8 还是 UTF-16？有无 SSO）。把结果同步到
  `core/wechat/wx_types.h` 的 `WxString/WxWString`。
- 发消息函数常需要一个**管理器单例**作 this：找 `getInstance`/全局指针，填 `get_msg_mgr`。

## 5. 收消息 Hook 点

- 找「分发/处理收到消息」的函数：常由网络回调或 CGI 响应解析后调用，参数是「消息对象」。
- 锚点：消息相关字符串、`OnMsg`/`HandleMsg`/`PushMsg` 类命名、或对消息数据库写入函数的
  上游。
- 填 `recv_msg_handler`，并在 `wx_hooks.cpp::ParseMessage` 里按消息对象的字段偏移把
  sender/room_id/content/type 读出来。

## 6. 动态验证

- 用 x64dbg 附到 WXWork，在你找到的地址下断，手动发一条消息看是否命中、参数是否符合预期。
- 确认无误后再把地址写进 `offsets.json`，注入测试。

## 7. 填表格式回顾（`offsets.json`）

```json
"send_text": { "pattern": "55 8B EC ... A1", "adjust": 0, "rel_call": false }
"get_self_info": { "rva": 1234567 }
```

优先 `pattern`，失败回退 `rva`。两者都填可兼顾「稳」与「快」。
