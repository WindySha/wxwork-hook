#pragma once

namespace vwork {

// 在 127.0.0.1:<api_port> 启动 /api 服务（阻塞）。通常在独立线程里跑。
void RunHttpServer();

// 请求停止（下次可优雅退出）。
void StopHttpServer();

} // namespace vwork
