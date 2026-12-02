# TI-84 AI

AI client and XIAO ESP32S3 Sense firmware for the TI-84 Plus CE Python, with optional OV5640 camera support.

## TI-84 Plus CE Python

The default PlatformIO environment is `xiao_esp32s3_ce`. The calculator runs the
native `TIAICE.8xp` program as USB host, and the XIAO provides a USB CDC serial
interface. Build the calculator program with the
[CE C/C++ Toolchain](https://ce-programming.github.io/toolchain/) on your PATH:

```sh
make -C calculator-ce
platformio run -e xiao_esp32s3_ce
```

Transfer `calculator-ce/bin/TIAICE.8xp` and the compatible CE runtime libraries
(`GRAPHX`, `SRLDRVCE`, and `USBDRVCE`) with TI Connect CE. Launch requires an
environment that supports native CE programs. Transfer success alone does not
verify native program launch.

For the stock-OS Mac USB demo, see the [bench workflow](tools/ce-bench/README.md)
and the [verified results and next run order](docs/CE-BENCH-LOG.md).

For the first bench test, use the calculator's mini-USB OTG host port and a USB
data cable to the XIAO. Verify VBUS and the calculator's power budget before
running Wi-Fi and the camera from the calculator's port. Test USB, then text and
photo requests, before any internal wiring. The 2.5 mm wiring and TI-BASIC
installation below apply only to the legacy `xiao_esp32s3` environment.

## Features

- Send typed prompts to DeepSeek V4.1 Flash 1017 through Vercel AI Gateway
- Reply with context from up to four prior text exchanges
- Take a photo and have it solved automatically
- Scroll through long responses line by line
- Web config portal for WiFi, API key, camera quality, and debug AP settings
- Three camera quality profiles: Fast (VGA), Balanced (SXGA), Sharp (UXGA)
- Camera debug hotspot (TI84CAM) with live preview page on port 81
- USB camera preview for development without changing the computer's WiFi
- Toggle the debug AP on or off from the config portal
- Settings stored in ESP32 flash (NVS) and persist across reboots
- One-command program install via `Send({1})` with automatic retry
- Auto-reconnect and DNS recovery for flaky WiFi

## Legacy TI-84 Plus hardware

| Part | Details |
|------|---------|
| Calculator | TI-84 Plus (non-CE) |
| Microcontroller | Seeed Studio XIAO ESP32S3 Sense |
| Camera | OV5640 |
| Connection | Internal wiring to calculator link port |

## Wiring

| TI Link Pin | ESP32 Pin |
|-------------|-----------|
| Tip | D0 |
| Ring | D1 |
| Sleeve | GND |

See `include/config.h` and `include/camera_pins.h` for the full pin definitions.

## Repo Layout

```
include/
  config.h            - link pins, prompts, model, camera settings
  camera_pins.h       - OV5640 pin mapping
  program_data.h      - generated tokenized TI-BASIC program
src/
  main.cpp            - TI link handling and command dispatch
  camera.h            - camera capture and preview helpers
  wifi_manager.h      - WiFi, config portal, debug AP, and camera debug server
  ai_gateway.h        - Vercel AI Gateway Responses client with retry and DNS recovery
  web_ui.h            - config portal HTML rendering
tools/
  build_program.py    - TI-BASIC source and tokenizer
  capture_serial.ps1  - serial log capture (timed, auto-detects COM port)
  start_capture_background.ps1 - start serial capture in a background process
  stop_capture_background.ps1  - stop the background capture process
platformio.ini        - PlatformIO environment
```

## Development Setup

For the prepared macOS environment, see [local setup](docs/LOCAL-SETUP.md).
Track parts, tools, and bench tests in the [build checklist](docs/BUILD-CHECKLIST.md).

You need three things installed before you can build:

1. **Python 3** -- https://www.python.org/downloads/
2. **Git** -- https://git-scm.com/downloads
3. **PlatformIO**
   - Option A: install the **PlatformIO IDE** VS Code extension
   - Option B: install **PlatformIO Core** for command-line builds (`pipx install platformio`)

After installing PlatformIO, open this project folder in VS Code or in your shell.

> If you use the VS Code extension you do not need to install PlatformIO Core separately.

PlatformIO docs: [VS Code extension](https://docs.platformio.org/en/latest/integration/ide/vscode.html) | [Core installation](https://docs.platformio.org/en/latest/core/installation/)

## Build and Flash

Build the firmware:

```bash
platformio run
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

## Legacy TI-84 Plus setup

Once the ESP32 is flashed, set up the calculator:

1. On the TI-84 home screen, type `Send({1})` and press ENTER.

   To find `Send(`: press **[2ND]** > **[CATALOG]** > **[LN]** > scroll to `Send(`

   This installs `prgmTIAI` on the calculator.

2. Run `prgmTIAI`.
3. Go to **SETTINGS > CONFIGURE**. The calculator will display an AP name.
4. On your phone or computer, connect to the **TI84AI** network (password: `12345678`).
5. Open the config page that appears and enter:
   - WiFi network name (SSID) and password
   - [Vercel AI Gateway API key](https://vercel.com/docs/ai-gateway/authentication-and-byok/api-keys)
   - Camera quality profile (optional, defaults to Balanced)
   - Whether to enable the TI84CAM debug hotspot (optional, on by default)
6. Save. The ESP32 will reboot with the new settings.
7. Back on the calculator, go to **SETTINGS > CONNECT**.

You're ready. Use **SEND MESSAGE** to type a prompt, **REPLY** to follow up, or **TAKE PHOTO** to snap and solve. Scroll through long responses with the up/down keys.

When finished, pop out a battery to completely kill power to the ESP32. A 1.5V or 1.2V battery works.

## Camera Debug Hotspot

When enabled and connected to WiFi, the ESP32 also starts a secondary AP called **TI84CAM** (password: `12345678`). Connect to it and visit `http://192.168.8.1:81/` to see a live camera preview. The debug AP can be toggled on or off from the config portal.

For a USB preview on the development Mac, keep the board connected and run:

```bash
.venv/bin/python tools/usb_camera_preview.py --port /dev/cu.usbmodemREPLACE_ME
```

Then open `http://127.0.0.1:8765/`. Use the current port reported by
`.venv/bin/pio device list`.

## Updating the Embedded TI-BASIC Program

If you edit the TI-BASIC source in `tools/build_program.py`:

```bash
python3 tools/build_program.py         # regenerate the tokenized program
platformio run --target upload         # flash the updated firmware
```

Then on the calculator, run `Send({1})` again to install the new version of `TIAI`.
