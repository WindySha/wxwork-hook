#include "http_server.h"
#include "config.h"
#include "api/dispatch.h"

#include <memory>

// 不定义 CPPHTTPLIB_OPENSSL_SUPPORT：保持纯 HTTP（本地回环，无需 TLS）。
#include <httplib.h>
#include <nlohmann/json.hpp>

using nlohmann::json;

namespace vwork {

static std::unique_ptr<httplib::Server> g_srv;

void RunHttpServer() {
    const auto& cfg = Config::Get();
    g_srv = std::make_unique<httplib::Server>();

    g_srv->Post("/api", [](const httplib::Request& req, httplib::Response& res) {
        json out;
        int type = -1;
        try {
            json in = json::parse(req.body.empty() ? "{}" : req.body);
            type = in.value("type", -1);
            json data = Dispatch(type, in);     // 核心分发
            out = {{"code", 0}, {"msg", "ok"}, {"data", data}};
        } catch (const std::exception& e) {
            out = {{"code", 1}, {"msg", std::string("error: ") + e.what()},
                   {"data", nullptr}, {"type", type}};
        }
        res.set_content(out.dump(), "application/json; charset=utf-8");
    });

    // 简单健康检查
    g_srv->Get("/ping", [](const httplib::Request&, httplib::Response& res) {
        res.set_content(R"({"code":0,"msg":"pong"})", "application/json");
    });

    // 只监听本地回环，降低被外部访问的风险。
    g_srv->listen("127.0.0.1", cfg.api_port);
}

void StopHttpServer() {
    if (g_srv) g_srv->stop();
}

} // namespace vwork
