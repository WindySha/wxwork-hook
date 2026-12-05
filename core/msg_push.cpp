#include "msg_push.h"
#include "config.h"

#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

// 不定义 CPPHTTPLIB_OPENSSL_SUPPORT：本地回环纯 HTTP。
#include <httplib.h>

namespace vwork {

namespace {
std::mutex              g_mtx;
std::condition_variable g_cv;
std::deque<std::string> g_queue;
std::atomic<bool>       g_running{false};
std::thread             g_worker;

void WorkerLoop() {
    const auto& cfg = Config::Get();
    httplib::Client cli("127.0.0.1", cfg.msg_port);
    cli.set_connection_timeout(2, 0);
    cli.set_write_timeout(2, 0);
    cli.set_read_timeout(3, 0);

    while (g_running) {
        std::string body;
        {
            std::unique_lock<std::mutex> lk(g_mtx);
            g_cv.wait(lk, [] { return !g_queue.empty() || !g_running; });
            if (!g_running && g_queue.empty()) break;
            body = std::move(g_queue.front());
            g_queue.pop_front();
        }
        // 失败就丢弃（也可改为重试/落盘）。宿主侧未起服务时不应拖垮这里。
        cli.Post("/msg", body, "application/json");
    }
}
} // namespace

void StartMsgPump() {
    if (g_running.exchange(true)) return;
    g_worker = std::thread(WorkerLoop);
}

void StopMsgPump() {
    if (!g_running.exchange(false)) return;
    g_cv.notify_all();
    if (g_worker.joinable()) g_worker.join();
}

void PushMessage(std::string json_body) {
    {
        std::lock_guard<std::mutex> lk(g_mtx);
        if (g_queue.size() > 1000) g_queue.pop_front();  // 背压：丢最旧
        g_queue.push_back(std::move(json_body));
    }
    g_cv.notify_one();
}

} // namespace vwork
