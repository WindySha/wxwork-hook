# -*- coding: utf-8 -*-
# wxwork-hook 示例：启动+注入 → 等登录 → 发消息 → 收消息回调
#
# 先用 CMake 构建出 inject_tool.exe 和 wxwork_hook.dll（见根 README）。
import json
import subprocess
import sys
import time
from http.server import BaseHTTPRequestHandler, HTTPServer
from threading import Thread

import requests  # pip install requests

DLL_PORT = 8989   # /api 端口
MY_PORT = 9000    # /msg 回调端口
INJECT_TOOL = r"..\build\Release\inject_tool.exe"
EXE_PATH = r"C:\Program Files (x86)\WXWork\WXWork.exe"  # 按需修改


class MsgHandler(BaseHTTPRequestHandler):
    def do_POST(self):
        if self.path == "/msg":
            n = int(self.headers.get("content-length", 0))
            body = self.rfile.read(n).decode("utf-8", "replace")
            try:
                print("[msg]", json.loads(body))
            except Exception:
                print("[msg raw]", body)
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.end_headers()
            self.wfile.write(b'{"result":"ok"}')

    def log_message(self, *a):  # 静音默认日志
        pass


def api(payload):
    r = requests.post(f"http://127.0.0.1:{DLL_PORT}/api", json=payload, timeout=10)
    return r.json()


def main():
    # 1) 起本地收消息服务
    Thread(target=lambda: HTTPServer(("127.0.0.1", MY_PORT), MsgHandler).serve_forever(),
           daemon=True).start()

    # 2) 注入并拉起企业微信
    cmd = [INJECT_TOOL, "start", str(DLL_PORT),
           f"--my_port={MY_PORT}", f"--exe_path={EXE_PATH}"]
    print("[*] 注入:", " ".join(cmd))
    subprocess.run(cmd, check=False)

    # 3) 轮询登录
    print("[*] 等待扫码登录…")
    while True:
        time.sleep(1)
        try:
            ret = api({"type": 1000})
            if ret.get("data", {}).get("data", {}).get("status") == 1:
                break
        except Exception:
            pass
    print("[+] 已登录")

    # 4) 个人信息
    print("[*] 个人信息:", api({"type": 1002}))

    # 5) 发文本给文件传输助手
    print("[*] 发消息:", api({"type": 3000, "user_id": "FILEASSIST", "msg": "我是文本消息"}))

    # 6) 阻塞，持续接收 /msg 回调
    print("[*] 监听消息中，Ctrl+C 退出…")
    while True:
        time.sleep(1)


if __name__ == "__main__":
    if sys.platform != "win32":
        print("本示例需在 Windows 上运行（企业微信 PC 客户端）。")
    main()
