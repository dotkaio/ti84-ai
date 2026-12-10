# TI-84 AI

AI client for the TI-84 Plus family, with XIAO ESP32-S3 Sense firmware and optional OV5640 camera support.

Two hardware paths exist:

| Path | Calculator | Connection | Status |
|------|-----------|------------|--------|
| **CE native (default)** | TI-84 Plus CE / CE Python with native-program support | Mini-USB OTG host port, USB data cable to XIAO | New three-menu client and matching firmware build; complete native camera-to-AI round trip pending hardware verification |
| **Legacy** (`xiao_esp32s3`) | TI-84 Plus (non-CE) | 2.5 mm link port, internal wiring | Original design; TI-BASIC program via `Send({1})` |

## Current Status

Updated December 10, 2026. The native calculator client and matching XIAO CE firmware implement **Scan question**, **History**, and **WiFi**. Both builds compile, and focused host tests cover the protocol, native UI state, WiFi selection/authentication logic, structured solutions, and history storage. These tests do not establish camera frame rate or a successful native AI round trip.

The new native client is installed byte-for-byte on the regular CE, and eight UI screens were checked using a physical calculator probe. The separate stock-OS Mac bench has previously verified calculator display, camera preview/capture, and Gateway requests. The newest XIAO firmware installation is pending a physical **BOOT/RESET** step; direct calculator-to-XIAO preview, authentication, and scan-to-solution behavior still require a complete hardware run. See the [bench log](docs/CE-BENCH-LOG.md) for exact evidence and outstanding checks.

## Native CE menu

| Position | Option | Flow |
| --- | --- | --- |
| **1** | **Scan question** | Open a continuous camera viewfinder, frame the question, press ENTER, see loading progress, then read the answer, recognized problem, and worked steps. |
| **2** | **History** | Browse problem-based chat titles, newest first, and reopen a saved solution. |
| **3** | **WiFi** | Scan available networks, choose one, enter its password on the calculator, and authenticate. |

Use UP/DOWN or number keys 1–3 to choose an option, ENTER to open it, and CLEAR to go back.

### Scan question

The XIAO prepares a 160×120 color preview for the calculator to display continuously. ENTER opens the loading screen immediately and submits one scan after any in-flight preview transfer finishes. The XIAO restores the configured photo quality, captures a fresh JPEG, and sends it directly to the AI. One AI request supplies a meaningful chat title, the recognized question, final results with labels/units, and numbered solution steps; a second title-generation request is unnecessary.

The answer viewer separates **Answer**, **Problem**, and **Steps**, with scrolling and calculator-readable mathematical notation. Unreadable or incomplete images request a retake instead of saving a fabricated solution.

The viewfinder retains its silent ten-second limit, starting with the first visible frame; no countdown is shown. CLEAR in the viewfinder leaves without sending a photo. CLEAR after the scan starts returns to the menu while the accepted job continues on the XIAO; its completed solution is available in History.

### History

The XIAO stores the newest **50 completed scan chats** in flash, including their titles, recognized problems, answers, and steps. Saved entries survive reboot and can be reopened without an internet connection. Writes are checked before replacement, and existing nonblank storage is never automatically formatted. If saving fails, the live result is explicitly marked **Not saved**.

This history belongs to the native XIAO workflow. Earlier stock-OS Mac-relay chats remain in their existing Mac storage and are not automatically migrated.

### WiFi

The calculator lists up to 16 detected networks, with signal and security information. Select a supported personal network and enter its password; open networks do not require one. Password entry is masked and supports upper/lowercase letters, numbers, and symbols. Successful credentials are saved; a failed join preserves the previous saved configuration.

The password-only flow supports open and personal WiFi. Enterprise authentication is unsupported in this build and is identified as requiring advanced setup. The existing web configuration portal still supplies the Gateway API key, camera profile, and debug hotspot controls. WiFi authentication itself does not require a Gateway key.

## TI-84 Plus CE / CE Python (default)

The default PlatformIO environment is `xiao_esp32s3_ce`. The calculator runs native `TIAICE.8xp` as a USB host; the XIAO presents a USB CDC interface. Both sides must support the matching [native protocol v2](docs/CE-PROTOCOL-V2.md). An older board firmware produces an update message.

### Build

Use the downloaded [CE C/C++ Toolchain](https://ce-programming.github.io/toolchain/) on the development Mac:

~~~sh
cd /Users/kaioferraz/Documents/Projects/ti84-ai
export PATH="/Users/kaioferraz/Documents/Projects/toolchain/CEdev/bin:/Users/kaioferraz/Documents/Projects/toolchain/CEdev/binutils/bin:$PATH"
make -B -C calculator-ce
platformio run -e xiao_esp32s3_ce
~~~

On another machine, put a compatible CE toolchain on PATH so `cedev-config` resolves, then run the same build commands from the repository root. The calculator output is `calculator-ce/bin/TIAICE.8xp`. Its build uses `-Oz`, compression, no C++ runtime, and `-Werror`; the image conversion and AI work run on the XIAO. See [native build and controls](calculator-ce/README.md) for the complete setup.

### Transfer and launch

Transfer `calculator-ce/bin/TIAICE.8xp` and matching CE runtime libraries **LibLoad**, **GRAPHX**, **SRLDRVCE**, and **USBDRVCE** with TI Connect CE. On an environment supporting native CE programs, launch `Asm(prgmTIAICE)`, then enter **5246 + ENTER** to open the menu. A successful transfer alone does not verify native launch.

The code is entered inside the native app. The separate stock-OS Mac relay's home-screen launcher is a different workflow.

### First hardware run

Use the calculator's mini-USB OTG host port and a USB data cable to the XIAO. Verify VBUS and the calculator's power budget before running WiFi and the camera from its port. Verify the USB handshake first, then each menu flow, before internal wiring.

The [stock-OS Mac bench](tools/ce-bench/README.md) remains available separately. It does not substitute for verification of the direct native path.

## Shared firmware features

- Three photo quality profiles: Fast (VGA), Balanced (SXGA), and Sharp (UXGA).
- Web configuration for WiFi, Gateway key, camera quality, and debug hotspot settings.
- Camera debug hotspot **TI84CAM**, with preview on port 81.
- USB camera preview on a development Mac without changing its WiFi network.
- Persistent settings in ESP32 NVS.
- Legacy typed prompts, replies with up to four exchanges of context, previous-answer recall, and reconnect/DNS recovery remain available through the legacy workflow.

## Legacy TI-84 Plus

This section applies only to the `xiao_esp32s3` environment and the original TI-84 Plus (non-CE).

### Wiring

| TI Link Pin | ESP32 Pin |
|-------------|-----------|
| Tip | D0 |
| Ring | D1 |
| Sleeve | GND |

The 2.5 mm wiring and TI-BASIC installation apply only to this path. See `include/config.h` and `include/camera_pins.h` for pin definitions.

### Calculator setup

1. On the TI-84 home screen, type `Send({1})` and press ENTER.

   To find `Send(`: press **[2ND]** > **[CATALOG]** > **[LN]** > scroll to `Send(`

   This installs `prgmTIAI` on the calculator.

2. Run `prgmTIAI`.
3. Go to **SETTINGS > CONFIGURE**. The calculator displays an AP name.
4. On your phone or computer, connect to the **TI84AI** network (password: `12345678`).
5. Open the config page and enter:
   - WiFi network name (SSID) and password
   - [Vercel AI Gateway API key](https://vercel.com/docs/ai-gateway/authentication-and-byok/api-keys)
   - Camera quality profile (optional, defaults to Balanced)
   - Whether to enable the TI84CAM debug hotspot (optional, on by default)
6. Save. The ESP32 reboots with the new settings.
7. Back on the calculator, go to **SETTINGS > CONNECT**.

Use **SEND MESSAGE** to type a prompt, **REPLY** to follow up, or **TAKE PHOTO** to snap and solve. Scroll long responses with the up/down keys.

When finished, pop out a battery to fully cut power to the ESP32. A 1.5 V or 1.2 V battery works.

## Repo Layout

```
include/
  config.h            - link pins, prompts, model, camera profiles, AP settings
  camera_pins.h       - OV5640 pin mapping
  program_data.h      - generated tokenized TI-BASIC program (legacy)
src/
  main.cpp            - link handling, command dispatch, TIAI_CE_USB path
  camera.h            - camera capture and preview helpers
  wifi_manager.h      - WiFi, config portal, debug AP, camera debug server
  ai_gateway.h        - Gateway client; structured native scan and legacy requests
  ce_scan.h           - background capture, AI request, and save stages
  scan_document.h     - bounded title/problem/answer/steps validation and encoding
  chat_store.h        - persistent newest-50 scan history with checked atomic writes
  ce_wifi.h           - native network scan and selected-network authentication
  ce_commands.h       - native protocol v2 command dispatch
  web_ui.h            - config portal HTML
calculator-ce/
  src/main.c          - three-menu native CE client, preview, results/history/WiFi
  src/viewfinder.c/.h  - retained JPEG decoder and regression fixtures
  src/picojpeg/        - vendored decoder retained for compatibility tests
  makefile            - CE build (uses cedev-config)
tools/
  build_program.py    - legacy TI-BASIC source and tokenizer
  usb_camera_preview.py - Mac USB camera preview server (port 8765)
  build_ce_math_result.py - builds a formatted TI-BASIC result program (bench)
  capture_serial.ps1  - serial log capture (timed, auto-detects COM port)
  start_capture_background.ps1 / stop_capture_background.ps1
  ce-bench/           - Mac USB bench: AI84 relay, math image, calculator screen capture
docs/
  CE-BENCH-LOG.md     - verified bench results and next run order
  CE-PROTOCOL-V2.md   - native preview, scan, history, and WiFi contracts
  BUILD-CHECKLIST.md  - parts, tools, and bench tests
  LOCAL-SETUP.md      - prepared macOS environment
  PURCHASE-LIST.md
  TI-84-XIAO-OTG.drawio - external OTG adapter schematic
storefront/           - separate web storefront app (Vinext/Cloudflare); not firmware
platformio.ini        - PlatformIO environments
requirements-dev.txt  - PlatformIO Core pin
```

## Development Setup

For the prepared macOS environment, see [local setup](docs/LOCAL-SETUP.md). Track parts, tools, and bench tests in the [build checklist](docs/BUILD-CHECKLIST.md).

You need three things before you can build:

1. **Python 3**: https://www.python.org/downloads/
2. **Git**: https://git-scm.com/downloads
3. **PlatformIO**
   - Option A: install the **PlatformIO IDE** VS Code extension
   - Option B: install **PlatformIO Core** for command-line builds (`pipx install platformio`)

After installing PlatformIO, open this project folder in VS Code or your shell.

> If you use the VS Code extension you do not need PlatformIO Core separately.

PlatformIO docs: [VS Code extension](https://docs.platformio.org/en/latest/integration/ide/vscode.html) | [Core installation](https://docs.platformio.org/en/latest/core/installation/)

## Build and Flash

Build the firmware (default CE environment):

```bash
platformio run
```

Build the legacy environment instead:

```bash
platformio run -e xiao_esp32s3
```

Flash to the ESP32:

```bash
platformio run --target upload
```

List connected serial devices if PlatformIO does not auto-detect the board:

```bash
platformio device list
```

Flash to a specific port if needed:

```bash
platformio run --target upload --upload-port /dev/ttyACM0
```

Open the serial monitor:

```bash
platformio device monitor --baud 115200
```

Or target a specific port:

```bash
platformio device monitor --port /dev/ttyACM0 --baud 115200
```

On Linux, if upload or monitor fails with `Permission denied`, add your user to the `dialout` group and sign out/in before retrying:

```bash
sudo usermod -aG dialout "$USER"
```

## Camera Debug Hotspot

When enabled and connected to WiFi, the ESP32 also starts a secondary AP called **TI84CAM** (password: `12345678`). Connect and visit `http://192.168.8.1:81/` for a live camera preview. Toggle the debug AP from the config portal.

For a USB preview on the development Mac, keep the board connected and run:

```bash
.venv/bin/python tools/usb_camera_preview.py --port /dev/cu.usbmodemREPLACE_ME
```

Then open `http://127.0.0.1:8765/`. Use the current port reported by `.venv/bin/pio device list`.

## Updating the Legacy TI-BASIC Program

Applies to the legacy `xiao_esp32s3` path only. If you edit the TI-BASIC source in `tools/build_program.py`:

```bash
python3 tools/build_program.py         # regenerate the tokenized program
platformio run -e xiao_esp32s3 --target upload  # flash the updated firmware
```

Then on the calculator, run `Send({1})` again to install the new version of `TIAI`.
