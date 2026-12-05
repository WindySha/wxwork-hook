#pragma once
#include <string>

namespace vwork {

// 把一条消息（已是 json 字符串）异步 POST 到 http://127.0.0.1:<msg_port>/msg。
// 内部用后台线程 + 队列，避免阻塞企业微信的消息线程。
void PushMessage(std::string json_body);

// 启动/停止后台推送线程。bootstrap 时启动。
void StartMsgPump();
void StopMsgPump();

} // namespace vwork
