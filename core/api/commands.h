#pragma once

namespace vwork {

// ===========================================================================
// /api 的 type 命令码
// ---------------------------------------------------------------------------
// 说明：原 vworkApi.dll 的具体数值在其 VMProtect 保护的代码里，无法静态读取，
// 其官方文档（showdoc）才是权威。这里定义的是**本框架自有的、自洽的一套**编号，
// 参考 demo.py 已知的几个（1000/1002/3000）并按类别扩展。你可以按需调整，只要
// 调用方和 dispatch.cpp 保持一致即可。
// ===========================================================================
enum CommandType : int {
    // --- 账号 / 登录 (1000+) ---
    CMD_LOGIN_STATUS      = 1000,  // 查询是否已登录
    CMD_SELF_INFO         = 1002,  // 当前登录者信息

    // --- 通讯录 (2000+) ---
    CMD_CONTACT_LIST      = 2000,  // 好友/同事列表
    CMD_CONTACT_DETAIL    = 2001,  // 单个联系人详情
    CMD_INTERNAL_CONTACTS = 2002,  // 企业内部成员列表
    CMD_EXTERNAL_CONTACTS = 2003,  // 外部联系人列表

    // --- 群 / 群成员 (2010+) ---
    CMD_ROOM_LIST         = 2010,  // 群列表
    CMD_ROOM_MEMBERS      = 2011,  // 群成员列表
    CMD_ROOM_DETAIL       = 2012,  // 群详情（公告等）

    // --- 发送消息 (3000+) ---
    CMD_SEND_TEXT         = 3000,  // 文本
    CMD_SEND_AT_TEXT      = 3001,  // 群内 @ 文本
    CMD_SEND_IMAGE        = 3002,  // 图片
    CMD_SEND_FILE         = 3003,  // 文件
    CMD_SEND_CARD         = 3004,  // 名片/链接/小程序卡片
    CMD_SEND_VIDEO        = 3005,  // 视频

    // --- CDN / 媒体 (4000+) ---
    CMD_CDN_UPLOAD_IMAGE  = 4000,  // CDN 上传图片
    CMD_CDN_DOWNLOAD      = 4001,  // CDN 下载
};

} // namespace vwork
