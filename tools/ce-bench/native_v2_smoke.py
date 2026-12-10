#!/usr/bin/env python3
"""Exercise CalculatorGPT V2 on XIAO USB. Default never submits an AI request."""
import argparse
import json
from pathlib import Path
import tempfile
import time
import serial


class Link:
    def __init__(self, port):
        self.serial = serial.Serial(port, 115200, timeout=0.05, write_timeout=2)
        self.serial.dtr = True
        self.serial.reset_input_buffer()
        self.request_id = 0

    def close(self):
        self.serial.close()

    def exact(self, length, deadline):
        data = bytearray()
        while len(data) < length:
            if time.monotonic() >= deadline:
                raise TimeoutError("Incomplete binary response")
            data.extend(self.serial.read(length - len(data)))
        return bytes(data)

    def header_line(self, deadline):
        # read_until() may return a fragment on its short serial timeout. Keep
        # accumulating until LF; never parse a fragment or consume binary data.
        line = bytearray()
        overflow = False
        while time.monotonic() < deadline:
            chunk = self.serial.read_until(b"\n", 256)
            if not chunk:
                continue
            available = 256 - len(line)
            overflow |= len(chunk) > available
            line.extend(chunk[:available])
            if chunk.endswith(b"\n"):
                if overflow:
                    if line.startswith(b"TIAI/2 "):
                        raise ValueError("Reply header exceeds protocol limit")
                    return b""  # Ignore an oversized diagnostic, not its tail.
                return bytes(line).rstrip(b"\r\n")
        raise TimeoutError("Incomplete response header")

    def exchange(self, verb, args="", timeout=15):
        self.request_id = self.request_id % 65535 + 1
        rid = self.request_id
        command = f"TIAI V2 {rid} {verb}" + (f" {args}" if args else "") + "\n"
        if len(command.encode("ascii")) > 256:
            raise ValueError("Command exceeds protocol limit")
        self.serial.write(command.encode("ascii"))
        self.serial.flush()
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            line = self.header_line(deadline)
            if not line.startswith(b"TIAI/2 "):
                continue
            fields = line.decode("ascii").split(" ", 3)
            if len(fields) < 3:
                raise ValueError("Malformed reply")
            if not fields[1].isdigit() or not 1 <= int(fields[1]) <= 65535:
                raise ValueError("Invalid reply ID")
            reply_id, kind = int(fields[1]), fields[2]
            if not kind or not all("A" <= c <= "Z" for c in kind):
                raise ValueError("Invalid reply kind")
            value = fields[3] if len(fields) == 4 else ""
            payload = None
            if kind in ("FRAME", "DOC"):
                if not value.isdigit():
                    raise ValueError("Invalid binary response length")
                length = int(value)
                if kind == "FRAME" and length != 19200:
                    raise ValueError("Unexpected preview size")
                if kind == "DOC" and not 0 < length <= 6144:
                    raise ValueError("Unexpected document size")
                payload = self.exact(length, deadline)
            if reply_id != rid:
                continue
            if kind == "ERR":
                raise RuntimeError(value)
            return kind, value, payload
        raise TimeoutError(f"No matching response for {verb}")


def write_frame(path, frame):
    from PIL import Image
    palette = []
    for c in range(256):
        palette.extend(((c >> 5) * 255 // 7, ((c >> 2) & 7) * 255 // 7, (c & 3) * 85))
    image = Image.frombytes("P", (160, 120), frame)
    image.putpalette(palette)
    image.convert("RGB").save(path)


def read_document(payload):
    fields = payload.split(b"\0")
    if len(fields) != 5 or fields[-1] != b"" or any(not field for field in fields[:4]):
        raise ValueError("Incomplete solution document")
    return dict(zip(("title", "problem", "answer", "steps"),
                    (field.decode("ascii") for field in fields[:4])))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True)
    parser.add_argument("--frames", type=int, default=3)
    parser.add_argument("--output", type=Path)
    parser.add_argument("--solve", action="store_true",
                        help="Capture a fresh photo and submit it to the configured AI Gateway")
    args = parser.parse_args()
    if not 1 <= args.frames <= 20:
        parser.error("--frames must be 1..20")
    output = args.output or Path(tempfile.mkdtemp(prefix="cgpt-v2-smoke-"))
    output.mkdir(parents=True, exist_ok=True)
    report = {"transport": "XIAO to Mac USB; not calculator FPS", "frames": []}
    link = Link(args.port)
    try:
        kind, value, _ = link.exchange("HELLO")
        if (kind, value) != ("OK", "CGPT2"):
            raise RuntimeError("Matching V2 firmware is not installed")
        report["handshake"] = value
        for i in range(args.frames):
            started = time.monotonic()
            kind, _, frame = link.exchange("PREVIEW")
            if kind != "FRAME":
                raise ValueError("Missing preview")
            elapsed = (time.monotonic() - started) * 1000
            write_frame(output / f"preview-{i + 1:02}.png", frame)
            report["frames"].append({"bytes": len(frame), "latency_ms": round(elapsed, 2)})
        kind, value, _ = link.exchange("HCOUNT")
        if kind != "COUNT":
            raise ValueError("Missing history count")
        report["history_count"] = int(value)
        if report["history_count"]:
            kind, value, _ = link.exchange("HLIST", "0")
            if kind != "CHAT":
                raise ValueError("Missing history entry")
            chat_id, title_hex = value.split(" ", 1)
            title = bytes.fromhex(title_hex).decode("ascii")
            kind, _, payload = link.exchange("HOPEN", chat_id)
            if kind != "DOC":
                raise ValueError("Missing history document")
            document = read_document(payload)
            if document["title"] != title:
                raise ValueError("History title/document mismatch")
            report["history_reopen"] = True
        kind, _, _ = link.exchange("WSCAN")
        if kind != "BUSY":
            raise ValueError("WiFi scan was not accepted")
        deadline = time.monotonic() + 15
        while True:
            kind, value, _ = link.exchange("WSCAN_STATUS")
            if kind == "COUNT":
                generation, count = map(int, value.split())
                if not 0 <= count <= 16:
                    raise ValueError("WiFi count out of bounds")
                security = {"open": 0, "personal": 0, "advanced": 0}
                for i in range(count):
                    kind, value, _ = link.exchange("WNET", f"{generation} {i}")
                    if kind != "NET":
                        raise ValueError("Missing network")
                    auth, rssi, ssid = value.split()
                    if not 1 <= len(bytes.fromhex(ssid)) <= 32:
                        raise ValueError("SSID length out of bounds")
                    security[("open", "personal", "advanced")[int(auth)]] += 1
                    if not -127 <= int(rssi) <= 0:
                        raise ValueError("RSSI out of bounds")
                report["wifi_network_count"] = count
                report["wifi_security_counts"] = security
                break
            if kind != "BUSY" or time.monotonic() >= deadline:
                raise TimeoutError("WiFi scan failed to finish")
            time.sleep(0.1)
        if args.solve:
            kind, job, _ = link.exchange("SCAN")
            if kind != "JOB":
                raise ValueError("Capture was not accepted")
            deadline = time.monotonic() + 210
            phases = []
            while True:
                kind, value, _ = link.exchange("JOB_STATUS", job)
                if kind == "DONE":
                    report["saved_chat_id"] = int(value)
                    kind, _, payload = link.exchange("HOPEN", value)
                    if kind != "DOC":
                        raise ValueError("Missing solution")
                    (output / "solution.json").write_text(json.dumps(read_document(payload), indent=2) + "\n")
                    report["solve_result"] = "completed"
                    break
                if kind == "RETAKE":
                    report["solve_result"] = "retake"
                    report["retake_reason"] = value
                    break
                if kind != "BUSY" or time.monotonic() >= deadline:
                    raise TimeoutError("AI job did not finish")
                if not phases or phases[-1] != value:
                    phases.append(value)
                time.sleep(0.25)
            report["solve_phases"] = phases
    finally:
        link.close()
        (output / "report.json").write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report, indent=2))
    print("Artifacts:", output)


if __name__ == "__main__":
    main()
