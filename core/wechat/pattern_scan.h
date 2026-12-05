#pragma once
#include <cstdint>
#include <string>

namespace vwork {

// 特征码（signature）扫描：在模块内存里找一段字节模式，? 代表通配。
// 返回命中地址，未命中返回 0。
//
// 模式语法（IDA 风格）："8B 45 ? 50 E8 ? ? ? ?"
//   - 两位十六进制 = 精确匹配
//   - "?" 或 "??"  = 通配一个字节
//
// 用途：企业微信每次升级函数地址都会变，固定偏移易失效；用稳定的指令特征码
// 在运行时定位函数入口，比硬编码 RVA 更耐升级。
uintptr_t PatternScan(const char* module_name, const std::string& pattern);

// 在指定内存区间扫描。
uintptr_t PatternScanRange(uintptr_t begin, uintptr_t end, const std::string& pattern);

// 取模块基址与大小（size 可为 nullptr）。
uintptr_t GetModuleRange(const char* module_name, size_t* size_out);

// 从命中点解析相对调用/跳转目标：addr 指向 E8/E9 指令，返回被调用函数绝对地址。
uintptr_t ResolveRelCall(uintptr_t call_site);

} // namespace vwork
