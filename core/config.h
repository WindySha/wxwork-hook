#pragma once
#include <string>

namespace vwork {

// 运行期配置，来自注入器设置的环境变量：
//   VWORK_API_PORT / VWORK_MSG_PORT / VWORK_KEY
struct Config {
    unsigned short api_port = 8989;   // 本 DLL 监听的 /api 端口
    unsigned short msg_port = 9000;   // 回调 /msg 的目标端口
    std::string    key;               // 可选标识 key

    static const Config& Get();       // 懒加载单例
};

} // namespace vwork
