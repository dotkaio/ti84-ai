# Local development setup

Setup date: 11-12-26. Local checkout: `/Users/kaioferraz/Documents/Projects/ti84-ai`.

Updated 12-01-26. The XIAO was previously flashed and booted, and a temporary
camera test captured a JPEG. The main firmware now includes that camera initialization
fix and selects DeepSeek V4.1 Flash 1017 through Vercel AI Gateway. The updated build has been flashed with hash verification and its boot confirmed.
The USB browser preview was verified at 1280×1024 through
`tools/usb_camera_preview.py`. Device-side inference, calculator link, and battery
tests remain pending. The board currently has no saved Wi-Fi or Gateway credentials. Kaio reports all necessary tools are available. Track bench
results in [BUILD-CHECKLIST.md](BUILD-CHECKLIST.md).

## Build on this Mac

Use the existing project-local toolchain cache for this checkout:

```sh
cd /Users/kaioferraz/Documents/Projects/ti84-ai
export PLATFORMIO_CORE_DIR="$PWD/.pio/core"
export PLATFORMIO_BUILD_DIR="$PWD/.pio/deepseek-build"
export PLATFORMIO_SETTING_ENABLE_TELEMETRY=no
```

These variables apply to the commands below. The current application output is
`.pio/deepseek-build/xiao_esp32s3/firmware.bin`. The earlier Gateway build in
`.pio/gateway-build` is preserved for recovery.

Python 3.12 and PlatformIO are installed in the project's `.venv` environment.
PlatformIO downloads the ESP32 platform, toolchains, and libraries on the first build.

```sh
cd /Users/kaioferraz/Documents/Projects/ti84-ai
.venv/bin/pio run -e xiao_esp32s3
```

Without the build-directory override, the default application image is `.pio/build/xiao_esp32s3/firmware.bin`.
Use PlatformIO's upload target when the board arrives; the application image alone
is not a complete first-flash image with bootloader and partition table.

To use the shorter commands in the main README:

```sh
cd /Users/kaioferraz/Documents/Projects/ti84-ai
source .venv/bin/activate
platformio run -e xiao_esp32s3
```

To recreate the Python environment, if needed:

```sh
cd /Users/kaioferraz/Documents/Projects/ti84-ai
python3.12 -m venv .venv
.venv/bin/python -m pip install -r requirements-dev.txt
.venv/bin/pio run -e xiao_esp32s3
```

The virtual environment and firmware build outputs are ignored by Git. PlatformIO's
toolchain cache for this checkout is `.pio/core` when the variables above are set.

## Bench connection

Start with the XIAO, camera expansion board, antenna, and USB-C data cable on the
bench. Keep the LiPo and internal calculator installation for after the USB-powered
prototype works.

List serial devices without flashing anything:

```sh
cd /Users/kaioferraz/Documents/Projects/ti84-ai
.venv/bin/pio device list
```

Identify the XIAO by comparing the list before and after connecting it. The macOS
port will normally resemble `/dev/cu.usbmodem...`; use the actual detected port.
Then run the upload and serial monitor commands separately:

```sh
.venv/bin/pio run -e xiao_esp32s3 --target upload --upload-port /dev/cu.usbmodemREPLACE_ME
.venv/bin/pio device monitor --port /dev/cu.usbmodemREPLACE_ME --baud 115200
```

`REPLACE_ME` is a placeholder, not a port detected during setup. Close the monitor
before another upload. Verify the current port each time the board is reconnected.

After verifying the external link cable wiring, use the calculator's `Send({1})`
command to install `prgmTIAI`, then follow the main README's first-time setup.
Enter Wi-Fi credentials and a Vercel AI Gateway API key through the device's configuration
portal when ready. Neither is needed to compile; do not put credentials in source.
The configured model is `deepseek/deepseek-v4.1-flash-1017`. Device-side API operation remains untested.

## TI-BASIC program

If editing the TI-BASIC source, regenerate its embedded header before rebuilding:

```sh
cd /Users/kaioferraz/Documents/Projects/ti84-ai
.venv/bin/python tools/build_program.py
.venv/bin/pio run -e xiao_esp32s3
```

This overwrites `include/program_data.h`. During initial setup, the generator was
instead run against a temporary output: 2,295 token bytes, zero unknown-character
warnings, and an exact match with the checked-in header.

## Original verification record — 11-12-26

- Source commit: `07293a53ca6149ceca34adf57e02e63656bcbbc6` on `master`.
- Host: Apple Silicon macOS.
- Python: 3.12.16.
- PlatformIO Core: 6.2.0, pinned in `requirements-dev.txt`.
- ESP32 platform: `espressif32@8.0.0`.
- Arduino framework package: `4.30312.261024`; ESP32-S3 framework libraries: `3.3.12`.
- Libraries: ArduinoJson `6.21.6`; ArTICL commit prefix `96639fe`.
- Firmware build: **PASS**, exit 0, using `.venv/bin/pio run -e xiao_esp32s3`.
- Reported RAM use: 66,104 / 327,680 bytes (20.2%).
- Reported flash use: 1,327,702 / 3,145,728 bytes (42.2%).
- Application image: 1,356,816 bytes; header magic `0xe9`, chip ID `9` (ESP32-S3).
- Application SHA-256: `556d746b4fd54391fa3b383f9c9b2375dc8bd6a38e32c01a1be06600b6b8be0e`.
- Bootloader, partition table, ELF, and application images exist and were read successfully.
- Full build log: `/Users/kaioferraz/Documents/Projects/ti84-ai/.pio/setup/build.log` (ignored by Git).
- Hardware and live API verification: pending component arrival.

One upstream compiler warning remains: ArTICL's `TIVar.cpp:19` returns `NAN` from
an integer-returning function in its unimplemented TI-89/TI-92 branch. It did not
fail compilation. No firmware source or upstream library was changed during setup.

The versions above record this successful build. The original `platformio.ini`
still uses an unpinned ESP32 platform, an ArTICL Git dependency, and an ArduinoJson
version range, so a future clean dependency resolution may select different versions.

## References

- [PlatformIO system requirements](https://docs.platformio.org/en/latest/core/installation/requirements.html)
- [Seeed XIAO ESP32-S3 getting started](https://wiki.seeedstudio.com/xiao_esp32s3_getting_started/)
