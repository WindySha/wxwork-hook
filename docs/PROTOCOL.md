# 协议说明 `/api` 与 `/msg`

## 控制接口 `/api`

- URL：`POST http://127.0.0.1:<dll_port>/api`
- Body：`application/json`，必含整数字段 `type`，其余为该命令的参数
- 返回：

```json
{ "code": 0, "msg": "ok", "data": { /* 命令结果 */ } }
```

`code != 0` 表示出错，`msg` 为原因。`data` 内层通常是 `{ "ok": true, "data": ... }`
或 `{ "ok": false, "error": "..." }`（由 wx_api 层产生）。

### type 码表（本框架编号，见 `core/api/commands.h`）

| type | 功能 | 参数 | 返回 data |
|---|---|---|---|
| 1000 | 登录状态 | — | `{status:0|1}` |
| 1002 | 个人信息 | — | `{wxid,name,...}` |
| 2000 | 通讯录/好友列表 | — | `[{wxid,name,...}]` |
| 2001 | 联系人详情 | `user_id` | `{...}` |
| 2002 | 企业内部成员 | — | `[...]` |
| 2003 | 外部联系人 | — | `[...]` |
| 2010 | 群列表 | — | `[{room_id,name,...}]` |
| 2011 | 群成员 | `room_id` | `[{wxid,room_nick_name,...}]` |
| 2012 | 群详情/公告 | `room_id` | `{...}` |
| 3000 | 发文本 | `user_id`, `msg` | `{sent:true}` |
| 3001 | 群 @ 文本 | `room_id`, `msg`, `at_list[]` | `{sent:true}` |
| 3002 | 发图片 | `user_id`, `image_path` | `{sent:true}` |
| 3003 | 发文件 | `user_id`, `file_path` | `{sent:true}` |
| 3004 | 名片/链接/小程序 | `user_id`, `card{...}` | `{sent:true}` |
| 3005 | 发视频 | `user_id`, `video_path` | `{sent:true}` |
| 4000 | CDN 上传图片 | `image_path` | `{cdnkey,aeskey,...}` |
| 4001 | CDN 下载 | `cdnkey`, `aeskey`, `save_path` | `{saved:true}` |

> `user_id` 可用特殊值 `FILEASSIST`（文件传输助手）做收发自测。

### 示例

```bash
# 登录状态
curl -s http://127.0.0.1:8989/api -d '{"type":1000}'
# 发文本
curl -s http://127.0.0.1:8989/api \
  -H 'Content-Type: application/json' \
  -d '{"type":3000,"user_id":"FILEASSIST","msg":"hello"}'
# 群内 @ 两个人
curl -s http://127.0.0.1:8989/api \
  -d '{"type":3001,"room_id":"xxx@chatroom","msg":"@A @B 通知","at_list":["A_id","B_id"]}'
```

## 消息回调 `/msg`

DLL 收到消息后 `POST http://127.0.0.1:<my_port>/msg`，body 为 JSON：

```json
{
  "sender":  "发送者 wxid",
  "room_id": "群 id（单聊为空）",
  "content": "文本内容",
  "type":    1,
  "raw_ptr": 0
}
```

字段取决于 `core/wechat/wx_hooks.cpp` 里 `ParseMessage` 按目标版本补全的偏移。
你的服务只需返回 `200` 即可。
