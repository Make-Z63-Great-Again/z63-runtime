#!/usr/bin/env python3
"""Serve the Z6III gamepad web configurator on 127.0.0.1:8765 and open it."""
import functools
import http.server
import os
import webbrowser

PORT = 8765
HOST = "127.0.0.1"


def main():
    tools_dir = os.path.dirname(os.path.abspath(__file__))
    handler = functools.partial(http.server.SimpleHTTPRequestHandler, directory=tools_dir)
    url = f"http://{HOST}:{PORT}/z6p_config.html"
    with http.server.ThreadingHTTPServer((HOST, PORT), handler) as httpd:
        print(f"Z6P 手柄配置页面: {url}")
        print("请用 Chrome 或 Edge 打开（按 Ctrl-C 退出）。")
        webbrowser.open(url)
        try:
            httpd.serve_forever()
        except KeyboardInterrupt:
            print("\n已停止。")


if __name__ == "__main__":
    main()
