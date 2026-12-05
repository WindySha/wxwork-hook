#include "config.h"

#include <cstdlib>
#include <windows.h>

namespace vwork {

static std::string GetEnvA(const char* name) {
    char buf[256]{};
    DWORD n = GetEnvironmentVariableA(name, buf, sizeof(buf));
    return (n > 0 && n < sizeof(buf)) ? std::string(buf, n) : std::string();
}

const Config& Config::Get() {
    static Config cfg = [] {
        Config c;
        std::string api = GetEnvA("VWORK_API_PORT");
        std::string msg = GetEnvA("VWORK_MSG_PORT");
        if (!api.empty()) c.api_port = (unsigned short)std::atoi(api.c_str());
        if (!msg.empty()) c.msg_port = (unsigned short)std::atoi(msg.c_str());
        c.key = GetEnvA("VWORK_KEY");
        return c;
    }();
    return cfg;
}

} // namespace vwork
