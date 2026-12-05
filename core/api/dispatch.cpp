#include "api/dispatch.h"
#include "api/commands.h"
#include "wechat/wx_api.h"

#include <stdexcept>
#include <string>
#include <vector>

using nlohmann::json;

namespace vwork {

// 小工具：从请求里取字符串/字符串数组参数。
static std::string S(const json& j, const char* k) {
    return j.contains(k) && j.at(k).is_string() ? j.at(k).get<std::string>() : std::string();
}
static std::vector<std::string> SV(const json& j, const char* k) {
    std::vector<std::string> v;
    if (j.contains(k) && j.at(k).is_array())
        for (auto& e : j.at(k)) if (e.is_string()) v.push_back(e.get<std::string>());
    return v;
}

json Dispatch(int type, const json& req) {
    using namespace vwork::wx;
    switch (type) {
        // --- 账号 ---
        case CMD_LOGIN_STATUS:      return LoginStatus();
        case CMD_SELF_INFO:         return SelfInfo();

        // --- 通讯录 / 群 ---
        case CMD_CONTACT_LIST:
        case CMD_INTERNAL_CONTACTS:
        case CMD_EXTERNAL_CONTACTS: return ContactList();
        case CMD_CONTACT_DETAIL:    return ContactDetail(S(req, "user_id"));
        case CMD_ROOM_LIST:         return RoomList();
        case CMD_ROOM_MEMBERS:      return RoomMembers(S(req, "room_id"));

        // --- 发送消息 ---
        case CMD_SEND_TEXT:         return SendText(S(req, "user_id"), S(req, "msg"));
        case CMD_SEND_AT_TEXT:      return SendAtText(S(req, "room_id"), S(req, "msg"),
                                                      SV(req, "at_list"));
        case CMD_SEND_IMAGE:        return SendImage(S(req, "user_id"), S(req, "image_path"));
        case CMD_SEND_FILE:         return SendFile(S(req, "user_id"), S(req, "file_path"));

        // --- CDN ---
        case CMD_CDN_UPLOAD_IMAGE:  return CdnUploadImage(S(req, "image_path"));

        default:
            throw std::runtime_error("unknown type: " + std::to_string(type));
    }
}

} // namespace vwork
