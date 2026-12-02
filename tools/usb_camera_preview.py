#!/usr/bin/env python3

import argparse
import html
import re
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

import serial


PAGE = b"""<!doctype html>
<html><head><meta name="viewport" content="width=device-width,initial-scale=1">
<title>TI-84 AI Camera</title><style>
body{margin:0;background:#0b0f14;color:#eef2f7;font:16px system-ui;padding:18px}
main{max-width:960px;margin:auto}h1{font-size:22px}p{color:#aab6c5}
img{display:block;width:100%;height:auto;background:#111827;border:1px solid #334155;border-radius:10px}
</style></head><body><main><h1>TI-84 AI Camera</h1>
<p id="status">Connecting to the XIAO over USB...</p><img id="camera" alt="Live camera preview">
<script>const image=document.getElementById('camera'),status=document.getElementById('status');
function next(){image.src='/frame.jpg?t='+Date.now()}image.onload=()=>{status.textContent='Live over USB';setTimeout(next,500)};
image.onerror=()=>{status.textContent='Waiting for camera...';setTimeout(next,1000)};next();</script>
</main></body></html>"""


class Camera:
    def __init__(self, port):
        self.serial = serial.Serial(port, 115200, timeout=0.35, write_timeout=2,
                                    exclusive=True)
        self.lock = threading.Lock()

    def ready(self):
        with self.lock:
            deadline = time.monotonic() + 8
            while time.monotonic() < deadline:
                self.serial.write(b"TI84_CAMERA_PING\n")
                if self.serial.readline().strip() == b"TI84_CAMERA_READY":
                    return True
            return False

    def frame(self):
        with self.lock:
            self.serial.reset_input_buffer()
            self.serial.write(b"TI84_CAMERA_CAPTURE\n")
            deadline = time.monotonic() + 18
            while time.monotonic() < deadline:
                line = self.serial.readline().strip()
                match = re.fullmatch(rb"TI84_CAMERA_JPEG (\d+)", line)
                if match:
                    size = int(match.group(1))
                    break
                if line == b"TI84_CAMERA_ERROR":
                    raise RuntimeError("camera capture failed")
            else:
                raise RuntimeError("camera returned no JPEG header")

            data = bytearray()
            deadline = time.monotonic() + 15
            while len(data) < size and time.monotonic() < deadline:
                data.extend(self.serial.read(min(8192, size - len(data))))
            if len(data) != size or not data.startswith(b"\xff\xd8") or not data.endswith(b"\xff\xd9"):
                raise RuntimeError("camera returned an incomplete JPEG")
            return bytes(data)


def make_handler(camera):
    class Handler(BaseHTTPRequestHandler):
        def do_GET(self):
            if self.path == "/" or self.path.startswith("/?"):
                self.send_response(200)
                self.send_header("Content-Type", "text/html; charset=utf-8")
                self.send_header("Cache-Control", "no-store")
                self.end_headers()
                self.wfile.write(PAGE)
                return
            if self.path.startswith("/frame.jpg"):
                try:
                    jpeg = camera.frame()
                except Exception as exc:
                    message = html.escape(str(exc)).encode()
                    self.send_response(503)
                    self.send_header("Content-Type", "text/plain; charset=utf-8")
                    self.end_headers()
                    self.wfile.write(message)
                    return
                self.send_response(200)
                self.send_header("Content-Type", "image/jpeg")
                self.send_header("Content-Length", str(len(jpeg)))
                self.send_header("Cache-Control", "no-store")
                self.end_headers()
                self.wfile.write(jpeg)
                return
            self.send_error(404)

        def log_message(self, format, *args):
            return

    return Handler


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--port", required=True)
    parser.add_argument("--listen", type=int, default=8765)
    args = parser.parse_args()

    camera = Camera(args.port)
    if not camera.ready():
        raise SystemExit("XIAO did not answer the USB camera handshake")
    server = ThreadingHTTPServer(("127.0.0.1", args.listen), make_handler(camera))
    print(f"TI-84 AI camera ready at http://127.0.0.1:{args.listen}/", flush=True)
    try:
        server.serve_forever()
    finally:
        server.server_close()
        camera.serial.close()


if __name__ == "__main__":
    main()
