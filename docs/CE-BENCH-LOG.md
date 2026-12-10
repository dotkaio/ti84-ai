# TI-84 Plus CE Python bench log

## 12-01-26

| Test | Result | Evidence |
| --- | --- | --- |
| XIAO USB camera preview | Pass | The Mac served two distinct, complete JPEG frames over USB. Kaio saw the preview update in the browser. |
| Stock calculator USB connection | Pass | The physical TI-84 Plus CE Python on OS 5.6.0.0020 acknowledged normal Direct USB link mode on the Mac. |
| Remote text on the physical screen | Pass | The Mac sent `"HELLO KAIO"` as individual USB key events. The TI-84 acknowledged every event. A USB screen capture and Kaio's visual check both confirmed the text on the home screen. |
| Vercel AI Gateway text stream | Pass | A separate request from the Mac to DeepSeek V4.1 Flash 1017 returned HTTP 200, one text delta, and the completion event. |
| Direct XIAO-to-calculator USB | Pending | The successful display test used the Mac as host. The external Mini-A OTG adapter and the stock Hub handshake were not tested. |
| Live AI text on the physical screen | Pass from Mac | Submitted a bench prompt to the temporary phone web bridge from the Mac. DeepSeek V4.1 Flash 1017 streamed through Vercel AI Gateway, and the calculator USB screen capture showed `THE CALCULATOR IS ONLINE` after the response was entered. |
| Math image to physical screen | Pass with web sample | Sent only an image crop of [OpenStax exercise 3.12](https://assets.openstax.org/oscms-prodcms/media/documents/CalculusVolume1-OP.pdf#page=257) to DeepSeek V4.1 Flash 1017 through Vercel AI Gateway. It streamed the correct transcription and derivative, `4*x^3`. The exact short result was sent over Mac USB and verified in a calculator screen capture. |
| Definite integral to physical screen | Pass with web sample | DeepSeek correctly read the negative lower bound, upper bound, and integrand from an image-only crop of [OpenStax exercise 170](https://assets.openstax.org/oscms-prodcms/media/documents/CalculusVolume1-OP.pdf#page=571). It returned `-3/2`, independently checked by evaluating the antiderivative at the endpoints. The TI-84 USB screen capture showed `INT -1 TO 2 IS -3/2`. Clearing while the previous MathPrint expression still had focus appended text inside it. Returning to the home entry before typing produced a clean display. |
| Formatted physical calculator result | Pass | Transferred a stock TI-BASIC program over Mac USB and launched it via the calculator's program menu. The screen showed the integral, exact answer, and work on separate rows. The Direct USB launch acknowledgement alone did not produce a visible result. |
| Live camera math sample | Retake | Captured a live JPEG from the XIAO. The close-up of a screen was blurred, with several text lines visible. It was excluded from the math vision test. |
| Phone-originated prompt | Pending | Verified the bridge page locally and confirmed it rejects unauthenticated submissions. A fresh QR code enables a separate attempt originating from the phone. |

The display test used the stock home screen and required no calculator app installation.

![Physical TI-84 screen showing the formatted integral](assets/ce-formatted-integral.png)

Texas Instruments lists [OS 5.8.5 for the TI-84 Plus CE Python](https://education.ti.com/en/software/search/ti-84-plus-ce-python). The bench tests used the installed 5.6.0.0020. TI [documents removal of ASM starting at 5.6 and no downgrade after updating](https://education.ti.com/en/software/details/en/4505D98069044C2099171B3BEC63E5B3/TI-84_Plus_CE_Python_OS).

## Improvements to verify next

1. Run a request from the phone itself, then test a camera capture through the Gateway to the calculator. The camera and text display have passed independently.
2. Make the temporary Mac bridge reproducible. Separate the full phone response from the short calculator view, bound the USB queue, verify the calculator is on the home screen before sending keys, and add cancellation. The bench renderer only supports short alphabetic text and spaces.
3. Before soldering, test a reversible standalone transport. For calculator-side input, [TI's micro:bit accessory pattern](https://education.ti.com/en/product-resources/tello-drone) is a candidate for a serial echo test on this exact OS and cable. For phone-driven display only, separately evaluate an [ESP32-S3 USB host](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-reference/peripherals/usb_host.html) with suitable VBUS power to replace the Mac's role.

## Next bench session

1. With the stock calculator and XIAO on the Mac, take a sharply focused photo of one printed equation under good light. Check the frame for legible signs and exponents before sending it to Gateway.
2. On paper or as isolated images, run a quadratic, derivative, and definite integral through DeepSeek V4.1 Flash 1017. Check exact transcription and answers, then verify the calculator shows separate problem, answer, and steps sections. The web-sourced derivative and integral are known-good controls.
3. Bench-test the external OTG adapter on the calculator and verify the standalone transport before soldering. Measure idle and active draw when the hardware path is stable.
4. Run the phone hotspot end-to-end test last.

See [the reproducible Mac bench workflow](../tools/ce-bench/README.md) and the [external adapter schematic](TI-84-XIAO-OTG.drawio).

## 2026-12-10 — native rebuild and UI verification

Rebuilt TIAICE with the user's downloaded toolchain at
`/Users/kaioferraz/Documents/Projects/toolchain/CEdev`, source version
`v15.0-29-g7643f1a7`. The C runtime/tools/libraries were newly built; compiler
and binutils bootstrap details are in [the native client README](../calculator-ce/README.md).

| Check | Result | Evidence / limit |
| --- | --- | --- |
| Native build | Pass | 15,238-byte TIAICE.8xp; same-toolchain prior-source baseline 18,610 bytes. |
| Program and runtime transfer | Pass | TIAICE and USBDRVCE read back byte-for-byte; LibLoad, GRAPHX and SRLDRVCE already matched. |
| Direct launch storage | Fixed | TIAICE now transfers to RAM, compatible with the connected regular CE's OS 5.1.5 archive restrictions. |
| Native UI rendering | Pass on real calculator | Temporary native probe rendered five production UI screens and saved the real framebuffer. Test-only sample inputs; no USB or AI functions in the probe. |
| UI cleanup | Pass | Test program, launcher and capture AppVar matched saved byte/hash claims before deletion; calculator returned to home. |
| Request/timer regressions | Pass on host | Twelve checks with USB/key/clock shims and sanitizers; cancellation/late-response isolation, bounds, sync and silent ten-second timeout. |
| JPEG rendering equivalence | Pass on host | 64 fixture cases match the previous decoder, including output pixels, failures and buffer guards. |
| Native camera-to-AI | Not verified in this run | XIAO was not enumerated on the Mac. Source retains preview, shutter command 5, and automatic AI submission; actual accessory transport must still be exercised. |

Final artifact SHA-256: `0cf1e6223e8553b49e0b324a77a6b6d67872a781aca3256583e4f234ad1d0098`.
Production main.c SHA-256 used for the UI capture:
`61d58147a68f7310b950b7022fb3cea64c382c075b2e2152c1d839c6f4e999f4`.
[Capture metadata](assets/native-ui/capture-info.json) records the five framebuffer
payloads. The response text in those screenshots is deterministic test text,
not a live AI response.

The renderer removes repeated coordinate divisions using a 513-byte horizontal
edge cache. This has not been benchmarked on the eZ80; no frame-rate claim is made.

## 2026-12-10 — Scan question, History and WiFi menu

The native menu now has three primary actions: **Scan question**, **History**
and **WiFi**. Scan opens the continuous preview, ENTER starts one capture/AI
job, and the result is divided into Answer, Problem and Steps. History keeps
the newest 50 titled completed scans on XIAO flash. WiFi lists detected networks
and accepts a masked password directly on the calculator. The v2 firmware
and native client must be installed together.

| Check | Result | Evidence / limit |
| --- | --- | --- |
| Downloaded CE toolchain build | Pass | `TIAICE.8xp` is 12,673 bytes, down from 15,238 bytes (16.8%). Warnings treated as errors; size optimization enabled. |
| XIAO CE firmware build | Pass | Static RAM 97,200/327,680 bytes; flash 1,332,558/3,145,728 bytes. Firmware file is 1,352,768 bytes. |
| Protocol boundary checks | Pass on host | 39 cases and 30,000 malformed-input trials under address/undefined-behavior sanitizers. |
| Native transport/UI checks | Pass on host | 14 checks, including stale replies, binary boundaries, drain/reset behavior, capture-once, structured documents and silent preview timeout. |
| Scan/history checks | Pass on host | Schema/math normalization, bounded records, CRC, retention, reboot recovery, interrupted writes, snapshots, storage preservation and lock failures. |
| WiFi checks | Pass on host | Scan/join timeouts, generation selection, password bounds, DHCP-aware status, successful-only credential persistence and preserving previous settings. |
| Eight new UI screens | Pass on physical CE | Production renderers with explicit test fixtures; all decoded 320x240 framebuffers inspected for clipping/readability. |
| Temporary probe cleanup | Pass | Removed only three exact hash-verified probe variables; returned calculator to home. |
| Production TIAICE transfer | Pass | Previous variable backed up; new program installed in RAM and read back byte-for-byte. Runtime libraries retained. |
| Current XIAO USB transport | Pass for existing firmware | Camera ping and legacy TIAI/1 ping answered. V2 HELLO returned unknown command, confirming old firmware remains installed. |
| XIAO v2 firmware installation | Pending manual BOOT/RESET | Automatic ROM-loader connection failed with no serial data. Attempt was a read-only backup; no flash write or erase occurred. |
| New live camera-to-AI flow | Not verified on hardware | Requires matching v2 XIAO firmware and a separate direct OTG run. Host tests and UI fixtures do not establish physical throughput or model accuracy. |
| New network authentication and history reboot | Not verified on hardware | Mock tests passed; actual radio join and flash persistence remain pending. |

[Physical UI evidence and metadata](assets/native-v2/README.md) |
[Native protocol and behavior](CE-PROTOCOL-V2.md)

Native file SHA-256:
`cd28324a197b4e003dda0e04cbb94a25a9c27b6484e15de95e8804d6d7c0411b`.
Read-back variable SHA-256:
`ea6f3bee22b7dae4c50fb1b2820dbb05c54e967e125141697f4cea83078ca0af`.
Firmware SHA-256:
`cea849d745947f6c825fa73e00363aa0159cb43133d9f2cd110d246078d0da4a`.

Use `sh tools/test_ce_v2.sh` for the reproducible host suite. After updating
the XIAO, `tools/ce-bench/native_v2_smoke.py --port <port>` checks HELLO,
preview frames, history and WiFi scan without submitting an AI request.
Its optional `--solve` performs a real capture/request; inspect camera framing
first. USB timing from that Mac test is not calculator preview frame rate.

The existing Mac stock-OS relay was restored after exclusive calculator USB
verification. Its startup log confirmed home-screen listening for `5246 ENTER`.
Three focused in-memory smoke-client checks also passed: fragmented headers
across short serial timeouts, stale binary documents containing header-like
bytes, and oversized diagnostics followed by a valid reply. No serial device
was opened by those parser checks.
