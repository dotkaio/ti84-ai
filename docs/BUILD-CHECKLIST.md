# TI-84 AI build checklist

Recorded 11-12-26. Checked items reflect Kaio's reported inventory unless marked
as software verification. The original inventory is retained below. Exact product
links and selected alternatives are in [PURCHASE-LIST.md](PURCHASE-LIST.md).
The battery candidate is identified there, but internal fit remains unverified.

## Current checkpoint — 12-01-26

- Kaio reports all necessary tools are now available. The dated inventory below is retained as the original record.
- Previous session verified XIAO flashing/boot and a temporary camera JPEG capture.
- Main firmware now zero-initializes the camera configuration and selects `deepseek/deepseek-v4.1-flash-1017`.
- Updated firmware build passed: RAM 20.2%, flash 38.8%; output `.pio/deepseek-build/xiao_esp32s3/firmware.bin`.
- TI-BASIC parity passed: 2,295 bytes, exact match with embedded program.
- Mac-side Gateway test passed using the environment key: `/v1/responses`, HTTP 200, response model `deepseek/deepseek-v4.1-flash-1017`, answer `4` to `2+2`. This verifies account/API access only.
- After USB reconnection, the updated image was flashed to the XIAO at `/dev/cu.usbmodem101`, app address `0x10000`; esptool verified its hash and serial boot/heartbeat passed.
- Boot reports Wi-Fi and Gateway credentials absent. Setup portal runs at `http://192.168.4.1`, camera page at `http://192.168.4.1:81/`; access from the Mac remains unverified until joined to the board network.
- USB browser preview passed on 12-01-26: the flashed main firmware served a validated 1280×1024 JPEG through `/dev/cu.usbmodem31101`, and the Mac browser established a live connection at `http://127.0.0.1:8765/`.
- Device-side Gateway inference and calculator link verification remain pending.
- Confirm current components and physical battery fit during bench assembly.

## Components

- [ ] 1× TI-84 Plus calculator, original non-CE model. Intended vendor: Walmart.
- [ ] 1× Seeed XIAO ESP32-S3 Sense, including the camera expansion board and compatible 2.4 GHz antenna. Intended vendor: DigiKey.
- [ ] 1× XIAO Sense-compatible OV5640 autofocus camera, only if the purchased kit does not include it. Intended vendor: DigiKey.
- [ ] 1× protected 3.7 V LiPo battery, approximately 500 mAh. Exact candidate, dimensions, connector/polarity, and charge/discharge ratings remain to be confirmed.
- [ ] 1× miniature on/off slide switch. Intended vendor: DigiKey. Confirm dimensions and DC rating for the final power circuit.
- [ ] 1× 2.5 mm stereo/TRS male plug-to-bare-wire cable for external link-port testing.
- [x] 1× USB-C data cable for programming and charging.

## Assembly materials

- [ ] Thin insulated hookup wire.
- [ ] Small perfboard.
- [ ] Kapton tape.
- [ ] Heat-shrink tubing.
- [ ] Double-sided mounting tape.

## Tools

- [ ] Temperature-controlled soldering iron with a fine tip.
- [ ] Solder and electronics flux.
- [ ] Desoldering braid or solder sucker.
- [x] Digital multimeter with continuity testing.
- [x] Precision screwdriver set, including T6 Torx and small Phillips bits.
- [x] Fine-point tweezers.
- [ ] Flush cutters.
- [x] Wire stripper suitable for thin 28–30 AWG wire.
- [x] Small pin vise with drill bits and a needle file for the camera opening.
- [ ] Helping-hands holder or small PCB vise.
- [ ] Magnifying glass or illuminated magnifier.
- [x] Safety glasses and solder-fume extractor.

## Prototype readiness

- [ ] All components together; verify the exact board and camera received.
- [x] Repository cloned locally.
- [x] Python environment and PlatformIO installed.
- [x] TI-BASIC generation checked against the embedded program: 2,295 bytes, exact match.
- [x] Firmware build passes and ESP32-S3 image is available; RAM 20.2%, flash 42.2%.
- [ ] XIAO detected over USB; firmware flashed and boot verified on the bench.
- [ ] Link cable tip/ring/sleeve identified by continuity testing; electrical connections verified before attaching the calculator.
- [ ] `Send({1})` installs `prgmTIAI` through the external link cable.
- [ ] Wi-Fi configuration persists after reboot.
- [ ] Typed prompt and follow-up produce readable responses on the calculator.
- [ ] Camera preview, text readability, focus, and photo response verified.
- [ ] LiPo and switch circuit specified; battery and board fit measured inside the calculator.
- [ ] Battery-powered operation, charging, and switch behavior verified.
- [ ] Internal mounting and camera opening completed after bench tests pass.

## Compatibility notes

Seeed's current documentation says Sense kits may ship with either OV3660 or
OV5640 during the camera transition. Confirm the exact included camera with the
seller before buying a separate OV5640. Use a module explicitly compatible with
XIAO Sense; the sensor name alone does not establish connector compatibility.
[Source: Seeed getting started](https://wiki.seeedstudio.com/xiao_esp32s3_getting_started/).

The firmware is configured for the non-CE TI-84 Plus, the XIAO ESP32-S3 board, and
the Sense camera pin mapping. `include/config.h` assigns link tip to D0 and ring
to D1. The TRS sleeve provides the common ground; identify the actual cable wires
with the multimeter rather than assuming colors.
[Source: ArTICL wiring](https://github.com/KermMartian/ArTICL#readme).

The original battery candidate was supplied without a URL or dimensions. The
purchase list now identifies Adafruit 1578 as a candidate; internal fit is still
unconfirmed. Capacity alone cannot establish physical fit. Seeed supports a rechargeable 3.7 V lithium battery
on the XIAO battery pads and USB charging; confirm the received board revision,
polarity, cell ratings, and switch circuit before battery assembly. Keep the XIAO
power supply separate from the calculator's battery supply for the initial bench
prototype, with the required common ground for the link.
[Source: Seeed battery usage](https://wiki.seeedstudio.com/xiao_esp32s3_getting_started/#battery-usage).

An autofocus-capable camera does not prove autofocus works in this firmware.
`src/camera.h` initializes the camera but contains no explicit autofocus setup;
focus on the received module remains a hardware test item.
