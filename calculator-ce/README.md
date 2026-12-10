# Native CalculatorGPT for TI-84 Plus CE

TIAICE is the small, native C client for the calculator-host / XIAO USB CDC path.
The separate stock-OS Mac bridge is documented in [the bench workflow](../tools/ce-bench/README.md).

## Build

Use the downloaded toolchain on this Mac:

```sh
cd /Users/kaioferraz/Documents/Projects/ti84-ai
export PATH="/Users/kaioferraz/Documents/Projects/toolchain/CEdev/bin:/Users/kaioferraz/Documents/Projects/toolchain/CEdev/binutils/bin:$PATH"
make -B -C calculator-ce
```

Output: `calculator-ce/bin/TIAICE.8xp`.

The makefile uses size optimization (`-Oz`), ZX7 compression, and no C++ runtime.
`ARCHIVED=NO` puts the program in RAM for direct native launch on the regular CE
running OS 5.1.5. TI documents that execution from archive requires CE OS 5.3 or
later: [archive behavior](https://education.ti.com/html/eguides/graphing/84plusce/en/content/eg_gsguide/m_variables/var_archive.HTML).

Matching runtime files from this downloaded checkout:

```text
/Users/kaioferraz/Documents/Projects/toolchain/src/libload/libload.8xv
/Users/kaioferraz/Documents/Projects/toolchain/src/graphx/graphx.8xv
/Users/kaioferraz/Documents/Projects/toolchain/src/srldrvce/srldrvce.8xv
/Users/kaioferraz/Documents/Projects/toolchain/src/usbdrvce/usbdrvce.8xv
```

Transfer the program and matching libraries. On an OS supporting native CE
programs, launch `Asm(prgmTIAICE)`, then enter `5246` and ENTER. A successful
transfer alone does not verify native launch. The Python model's stock-OS Mac
demo remains a separate program and transport.

## Controls

The main menu contains Ask a question, Reply, Take photo, Last answer, and
Settings. UP/DOWN changes the selection, ENTER opens it, and number keys 1–5
open an action directly. Settings contains Connect Wi-Fi, Wi-Fi & gateway,
and Disconnect Wi-Fi; CLEAR returns to the main menu.

The editor supports ALPHA to switch letters/numbers, DEL to erase, ENTER to
send, and CLEAR to go back. Text stays within the screen. Long answer pages
scroll with UP/DOWN.

Take photo opens the viewfinder. Its silent ten-second timeout begins after
the first frame is visible; there is no countdown. CLEAR returns to the menu.
ENTER finishes any in-progress preview transfer, then sends the shutter command
directly to XIAO. Firmware command 5 captures a fresh full-quality JPEG and
submits it to AI without another confirmation screen. That shutter JPEG is
distinct from the preceding preview frame.

CLEAR during an AI request returns to the menu. The accessory may still finish
the request; the client drains its response before accepting another command.
Within a connection, this prevents a cancelled answer from becoming the next
answer. PING checks CE firmware on each new USB connection. The current wire
protocol has no request IDs; recovery after repeated physical reconnects during
an in-flight operation still needs hardware validation.

## Size and rendering

The 2026-12-10 build is **15,238 bytes**, compared with **18,610 bytes** for
the prior source built using the same downloaded toolchain (18.1% smaller).

The UI uses the built-in font and eight palette colors. Menu navigation redraws
only the old and new rows. It needs no image assets or additional UI libraries.
White text uses an explicit transparency index, so selected labels remain visible.

The preview renderer caches horizontal block edges in 513 bytes of static RAM.
For an SXGA 4:2:0 JPEG this reduces coordinate divisions from 58,880 to 353.
No calculator frame-rate gain has been measured; full-resolution JPEG transfer
and decode remain significant costs.

## Verification

```sh
sh calculator-ce/tests/run-main-state.sh
.venv/bin/python -m unittest discover -s calculator-ce/tests -v
```

Twelve state-machine checks cover cancellation, late replies, partial writes,
handshake filtering, command bounds, and the ten-second timer using host
USB/key/clock shims. Decoder tests compare every pixel and failure result against
the previous renderer for 64 valid and invalid JPEG cases.

Five UI screens were rendered by the real regular TI-84 Plus CE using a temporary
native probe containing the unchanged production UI functions. The probe used
deterministic sample inputs, captured the actual GraphX framebuffer, and returned
to TI-OS. Its temporary programs and capture AppVar were removed only after
byte/hash verification. These images prove rendering, not a live AI answer:

![Main menu rendered on the calculator](../docs/assets/native-ui/menu_take_photo.png)

![Question editor rendered on the calculator](../docs/assets/native-ui/question_input.png)

![Sample answer rendered on the calculator](../docs/assets/native-ui/paged_answer.png)

The final TIAICE and matching USBDRVCE were transferred and read back byte for
byte. Existing LibLoad, GRAPHX, and SRLDRVCE already matched. The XIAO was not
enumerated on the Mac during this verification; the new native build's direct
camera-to-AI path remains to be exercised with the actual accessory connection.

## Downloaded toolchain bootstrap

The source checkout is `v15.0-29-g7643f1a7`
(`7643f1a71e0d669f67dda22e8a4c38041812ce8a`). Its converter tools, C runtime,
startup code, headers, and CE libraries were built locally. The compiler and
binutils use explicit symlinks to the existing prebuilt eZ80 Clang 19.1.0 and GNU
binutils 2.46. This avoids building a new LLVM for an all-C program.

The source checkout's unused libc++ needs newer compiler features, so the
successful bootstrap built only the C components:

```sh
cd /Users/kaioferraz/Documents/Projects/toolchain
git submodule update --init --recursive tools/convbin tools/convfont tools/convimg
PATH="/Users/kaioferraz/Documents/Projects/ti84-ai/CEdev/bin:/Users/kaioferraz/Documents/Projects/ti84-ai/CEdev/binutils/bin:$PATH" \
make -j4 install SRCS='ce crt libc softfloat' \
  DESTDIR=/Users/kaioferraz/Documents/Projects/toolchain PREFIX=CEdev
```

The toolchain's installed compiler/binutils links must remain valid. No global
toolchain or calculator OS update was needed.
