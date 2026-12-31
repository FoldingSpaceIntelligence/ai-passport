"""Loopback-only Badge Studio. Never serve project files, logs, or a serial device."""

import argparse
import json
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import os
import webbrowser
from pathlib import Path

from PIL import Image
from pack import prepare, qr, VERSION, ROOT, png
import struct

WEB = Path(__file__).parent / "web"
FILES = {
    "/": ("index.html", "text/html; charset=utf-8"),
    "/app.js": ("app.js", "text/javascript"),
    "/style.css": ("style.css", "text/css"),
    "/game.wasm": ("game.wasm", "application/wasm"),
}


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def send(self, code, data, mime="application/json"):
        if not isinstance(data, bytes):
            data = json.dumps(data, ensure_ascii=False).encode()
        self.send_response(code)
        self.send_header("Content-Type", mime)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.send_header(
            "Content-Security-Policy",
            "default-src 'self'; script-src 'self' 'wasm-unsafe-eval'; img-src 'self' data: blob:; frame-ancestors 'none'; base-uri 'none'; form-action 'none'",
        )
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        if self.headers.get("Host") != self.server.address:
            return self.send(403, {})
        if self.path == "/catalog":
            rest = (ROOT / "main/assets/nil_avatar_clips.bin").read_bytes()[16:8208]
            im = Image.new("RGB", (64, 64))
            im.putdata(
                [
                    (v >> 11 << 3, (v >> 5 & 63) << 2, (v & 31) << 3)
                    for (v,) in struct.iter_unpack("<H", rest)
                ]
            )
            return self.send(200, {"avatar": png(im), "version": VERSION})
        if self.path not in FILES:
            return self.send(404, {})
        name, mime = FILES[self.path]
        self.send(200, (WEB / name).read_bytes(), mime)

    def do_POST(self):
        if (
            self.headers.get("Host") != self.server.address
            or self.headers.get("Origin") != "http://" + self.server.address
            or self.headers.get_content_type() != "application/json"
        ):
            return self.send(403, {})
        try:
            n = int(self.headers.get("Content-Length", "0"))
            if not 0 < n <= 14_000_000:
                raise ValueError("请缩小文件后重试。")
            data = json.loads(self.rfile.read(n))
            if self.path == "/qr":
                return self.send(200, qr(data["kind"], data.get("source"))[1])
            if self.path == "/prepare":
                return self.send(200, {"id": prepare(data)})
            self.send(404, {})
        except ValueError as exc:
            self.send(400, {"error": str(exc)[:140]})
        except Exception:
            self.send(400, {"error": "无法生成，请检查输入及本机目录权限。"})


if __name__ == "__main__":
    os.umask(0o077)
    args = argparse.ArgumentParser()
    args.add_argument("--port", type=int, default=4174)
    args.add_argument("--no-open", action="store_true")
    opts = args.parse_args()
    with ThreadingHTTPServer(("127.0.0.1", opts.port), Handler) as server:
        server.address = "127.0.0.1:" + str(server.server_port)
        url = "http://" + server.address + "/"
        print("Badge Studio v" + VERSION, url, flush=True)
        if not opts.no_open:
            webbrowser.open(url)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass
