#pragma once
#include <nlohmann/json.hpp>

namespace vwork {

// 按 type 码把请求分发到对应能力，返回 data（供 http_server 包进统一返回）。
// req 是完整请求 json（含 type 及各参数）。未知 type 抛 std::runtime_error。
nlohmann::json Dispatch(int type, const nlohmann::json& req);

} // namespace vwork
