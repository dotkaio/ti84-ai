'use strict';

const { spawn } = require('node:child_process');
const { existsSync } = require('node:fs');
const fs = require('node:fs/promises');
const { randomUUID } = require('node:crypto');
const { homedir } = require('node:os');
const path = require('node:path');

const photoDir = path.join(homedir(), 'Library', 'Application Support', 'AI84');
const serialAdapter = String.raw`
import base64, json, re, sys, time
try:
    import serial
    from serial.tools import list_ports
except ImportError:
    sys.exit("Select a Python interpreter with pyserial using AI84_PYTHON.")

def select_port(preferred):
    if preferred:
        return preferred
    ports = [p.device for p in list_ports.comports() if p.vid in (0x303a, 0x2886)]
    if len(ports) != 1:
        raise ValueError("Connect the XIAO to the Mac or set AI84_XIAO_PORT to its serial port.")
    return ports[0]

def request(port, cmd, prefix, seconds):
    port.write(cmd.encode("ascii") + b"\n")
    deadline = time.monotonic() + seconds
    fragment = b""
    while time.monotonic() < deadline:
        fragment += port.read_until(b"\n", 1024)
        if not fragment.endswith(b"\n"):
            if len(fragment) > 8192:
                raise ValueError("XIAO returned an invalid serial frame.")
            continue
        line, fragment = fragment.rstrip(b"\r\n"), b""
        if line == b"TI84_CAMERA_ERROR":
            raise ValueError("The XIAO camera could not capture a frame.")
        if line.startswith(prefix):
            return line[len(prefix):].decode("ascii")
    raise TimeoutError("No XIAO reply to " + cmd.split()[0] + "; check the port and firmware.")

def exchange(port, op):
    def ce(cmd, seconds=6):
        return request(port, "TIAI " + cmd, b"TIAI/1 ", seconds)
    if op["action"] == "take-photo":
        length = int(request(port, "TI84_CAMERA_CAPTURE", b"TI84_CAMERA_JPEG ", 22))
        if not 4 <= length <= 2 * 1024 * 1024:
            raise ValueError("Camera frame exceeded the size limit.")
        frame = bytearray()
        deadline = time.monotonic() + 22
        while len(frame) < length and time.monotonic() < deadline:
            frame.extend(port.read(min(8192, length - len(frame))))
        if len(frame) != length or frame[:2] != b'\xff\xd8' or frame[-2:] != b'\xff\xd9':
            raise ValueError("Incomplete XIAO JPEG.")
        return base64.b64encode(frame).decode("ascii")
    try:
        ready = ce("PING", 3) == "CE READY"
    except TimeoutError:
        ready = False
    if op["action"] == "status":
        if ready:
            return "XIAO USB command link online. WiFi state unreported."
        request(port, "TI84_CAMERA_PING", b"TI84_CAMERA_READY", 5)
        return "XIAO camera online. AI command link unavailable."
    if not ready:
        raise ValueError("XIAO did not identify the CE command firmware.")
    reply = ce(op["command"], 95)
    if op["action"] == "connect":
        deadline = time.monotonic() + 35
        while reply == "READY" and time.monotonic() < deadline:
            time.sleep(.4)
            reply = ce("POLL")
        if reply == "READY":
            raise TimeoutError("WiFi connection has not reported an outcome.")
    if reply.startswith("ERR:"):
        raise ValueError(reply[4:].strip())
    if op["action"] in ("ask", "reply", "snap-solve") and len(reply) == 80:
        # The firmware exposes a five-row window of padded 16-character lines.
        # Scroll by one row until the last window repeats or the 72-line cap is reached.
        def rows(window):
            return [window[i:i+16].rstrip() for i in range(0, 80, 16)]
        lines = rows(reply)
        for _ in range(67):
            following = ce("6")
            if following == reply:
                break
            if len(following) != 80 or following[:64] != reply[16:]:
                raise ValueError("Unexpected XIAO answer window.")
            lines.append(following[64:].rstrip())
            reply = following
        return "\n".join(lines).strip()
    return reply.strip()

try:
    op = json.load(sys.stdin)
    with serial.Serial(port=None, baudrate=115200, timeout=.35, write_timeout=2, exclusive=True) as port:
        port.dtr = False
        port.rts = False
        port.port = select_port(op.get("port"))
        port.open()
        port.dtr = True
        time.sleep(1)
        port.reset_input_buffer()
        print(exchange(port, op))
except (ValueError, TimeoutError, OSError, serial.SerialException) as e:
    sys.exit(str(e))
`;

function run(executable, args, input, timeoutMs) {
  return new Promise((resolve, reject) => {
    const child = spawn(executable, args, { stdio: ['pipe', 'pipe', 'pipe'] });
    const buffer = [];
    let bytes = 0;
    let diagnostic = '';
    const timer = setTimeout(() => {
      child.kill('SIGKILL');
      reject(new Error('Command timed out. Its outcome is unknown.'));
    }, timeoutMs);
    child.stdout.on('data', chunk => {
      bytes += chunk.length;
      if (bytes > 3 * 1024 * 1024) { child.kill('SIGKILL'); return; }
      buffer.push(chunk);
    });
    child.stderr.on('data', chunk => { diagnostic = (diagnostic + chunk).slice(-1000); });
    child.stdin.on('error', () => {}); // Errors from failed spawns/exits are handled below.
    child.once('error', err => { clearTimeout(timer); reject(err); });
    child.once('close', code => {
      clearTimeout(timer);
      if (code !== 0) reject(new Error(diagnostic.trim() || 'XIAO command failed.'));
      else resolve(Buffer.concat(buffer).toString('utf8').trimEnd());
    });
    child.stdin.end(input);
  });
}

async function dispatch(action, prompt = '', options = {}) {
  const photo = path.join(options.directory || photoDir, 'last-photo.jpg');
  if (action === 'forget') return 'This XIAO firmware has no forget WiFi command. Credentials unchanged.';
  if (action === 'ask-photo') {
    try { await fs.access(photo); } catch { return 'Take a photo first.'; }
    if (!process.env.AI_GATEWAY_API_KEY) return 'Set the bench Gateway key to solve the saved photo.';
    if (prompt.trim()) return 'Saved photo supports math transcription and solving only.';
    return run(process.execPath, [path.join(options.bench || __dirname, 'math-image.cjs'), photo], '', 35000);
  }
  const numeric = { connect: '1', disconnect: '2', setup: '3', 'snap-solve': '5' };
  let command = numeric[action];
  if (action === 'ask' || action === 'reply') {
    prompt = prompt.trim();
    if (!prompt || /[^ -~]/.test(prompt)) throw new Error('Use one line of plain ASCII text.');
    command = action.toUpperCase() + ' ' + prompt;
    if (('TIAI ' + command).length > 255) throw new Error('Question exceeds the XIAO serial limit.');
  } else if (typeof command !== 'string' && action !== 'status' && action !== 'take-photo') {
    throw new Error('Unknown AI84 action.');
  }
  const venv = path.resolve(options.bench || __dirname, '../../.venv/bin/python');
  const python = options.python || process.env.AI84_PYTHON || (existsSync(venv) ? venv : 'python3');
  const value = await run(python, ['-c', serialAdapter], JSON.stringify({
    action, command, port: options.port || process.env.AI84_XIAO_PORT
  }), options.timeoutMs ?? 200000);
  if (action !== 'take-photo') return value;
  await fs.mkdir(path.dirname(photo), { recursive: true, mode: 0o700 });
  const temp = photo + '.' + randomUUID();
  try {
    await fs.writeFile(temp, Buffer.from(value, 'base64'), { flag: 'wx', mode: 0o600 });
    await fs.rename(temp, photo);
  } finally { await fs.rm(temp, { force: true }); }
  return 'Photo saved on the Mac. Choose Ask about photo to solve printed math.';
}

module.exports = { dispatch };
