#pragma once

namespace vwork {
namespace wx {

// 在收消息处理函数处安装 inline hook：每来一条消息，解析后 POST 到 /msg，
// 再转调原函数让企业微信正常处理。offset 未解析时返回 false（不影响其余功能）。
bool InstallRecvHook();
void RemoveRecvHook();

} // namespace wx
} // namespace vwork
