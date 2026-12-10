# TI-84 AI

AI client for the TI-84 Plus family, with XIAO ESP32-S3 Sense firmware and optional OV5640 camera support.

Two hardware paths exist:

| Path | Calculator | Connection | Status |
|------|-----------|------------|--------|
| **CE native (default)** | TI-84 Plus CE Python | Mini-USB OTG host port, USB data cable to XIAO | Bench-verified in parts; direct XIAO-to-calculator OTG not yet verified |
| **Legacy** (`xiao_esp32s3`) | TI-84 Plus (non-CE) | 2.5 mm link port, internal wiring | Original design; TI-BASIC program via `Send({1})` |

## Current Status

Last updated from the [bench log](docs/CE-BENCH-LOG.md) dated 12-01-26. Work in progress on `calculator-ce/` (Take Picture view, JPEG decoder) and `tools/ce-bench/` is not yet committed.

Verified on the stock Mac-hosted USB bench:

- Stock TI-84 Plus CE Python (OS 5.6.0.0020) acknowledges USB link mode.
- Remote text on the calculator screen.
- DeepSeek V4.1 Flash 1017 through Vercel AI Gateway, streamed text.
- Math sample answers displayed on the calculator, including a formatted TI-BASIC result page.
- XIAO USB camera preview from the Mac.

Still pending:

- Direct XIAO-to-calculator USB through the external OTG adapter.
- Native `TIAICE.8xp` launch and AI round trip on the calculator.
- Camera capture through the Gateway to the calculator.
- Phone-originated prompts.
- Battery and power-budget measurements.

## Features

- Send typed prompts to DeepSeek V4.1 Flash 1017 through Vercel AI Gateway
- Reply with context from up to four prior exchanges (`ConversationTurn` x 4)
- Restore the previous answer from the menu
- Take a photo and have it solved automatically
- Optional "repeat image text before answer" mode (off by default)
- Scroll through long responses line by line
- Web config portal for WiFi (including WPA2-Enterprise identity), Gateway key, camera quality, and debug AP
- Three camera quality profiles: Fast (VGA), Balanced (SXGA, default), Sharp (UXGA)
- Camera debug hotspot (TI84CAM) with live preview on port 81, toggleable from the portal
- USB camera preview for development without changing the computer's WiFi
- Settings stored in ESP32 flash (NVS) and persist across reboots
- Auto-reconnect and DNS recovery for flaky WiFi

## TI-84 Plus CE Python (default)

The default PlatformIO environment is `xiao_esp32s3_ce`. The calculator runs the native `TIAICE.8xp` program as a USB host. The XIAO presents a USB CDC serial interface.

### Build

Put the [CE C/C++ Toolchain](https://ce-programming.github.io/toolchain/) on your PATH so `cedev-config` resolves (a copy is vendored under `CEdev/`, which is untracked). Then:

```sh
make -C calculator-ce
platformio run -e xiao_esp32s3_ce
```

The calculator build writes `calculator-ce/bin/TIAICE.8xp`. The makefile uses `-Werror`.

### Transfer and launch

Transfer `calculator-ce/bin/TIAICE.8xp` and the CE runtime libraries (`GRAPHX`, `SRLDRVCE`, `USBDRVCE`) with TI Connect CE. Launch requires an environment that supports native CE programs. A successful transfer does not verify launch.

### First bench test

Use the calculator's mini-USB OTG host port and a USB data cable to the XIAO. Verify VBUS and the calculator's power budget before running Wi-Fi and the camera from the calculator's port. Test USB first, then text and photo requests, before any internal wiring.

For the Mac-hosted bench that works today on stock OS, see the [bench workflow](tools/ce-bench/README.md). Next steps are listed in the [bench log](docs/CE-BENCH-LOG.md).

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
  ai_gateway.h        - Vercel AI Gateway Responses client with retry and DNS recovery
  web_ui.h            - config portal HTML
calculator-ce/
  src/main.c          - native TI-84 Plus CE Python client (USB OTG)
  src/viewfinder.c/.h - JPEG thumbnail decoder for Take Picture (in progress)
  src/picojpeg/       - vendored picojpeg decoder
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
