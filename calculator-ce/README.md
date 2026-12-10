# Native CalculatorGPT for TI-84 Plus CE

TIAICE is the native C client for the calculator-host / XIAO USB CDC path.
The separate stock-OS Mac bridge is documented in
[the bench workflow](../tools/ce-bench/README.md).

## Build and install

Use the downloaded toolchain on this Mac:

~~~sh
cd /Users/kaioferraz/Documents/Projects/ti84-ai
export PATH="/Users/kaioferraz/Documents/Projects/toolchain/CEdev/bin:/Users/kaioferraz/Documents/Projects/toolchain/CEdev/binutils/bin:$PATH"
make -B -C calculator-ce
~~~

Output: calculator-ce/bin/TIAICE.8xp. The matching XIAO build is the
xiao_esp32s3_ce PlatformIO environment. Both sides must support the CGPT2
handshake; an older firmware shows an update message.

The makefile uses size optimization (-Oz), ZX7 compression, and no C++ runtime.
ARCHIVED=NO places the program in RAM for direct native launch on the regular CE
running OS 5.1.5. TI documents that execution from archive requires CE OS 5.3
or later:
[archive behavior](https://education.ti.com/html/eguides/graphing/84plusce/en/content/eg_gsguide/m_variables/var_archive.HTML).

Matching runtime files from this downloaded checkout:

~~~text
/Users/kaioferraz/Documents/Projects/toolchain/src/libload/libload.8xv
/Users/kaioferraz/Documents/Projects/toolchain/src/graphx/graphx.8xv
/Users/kaioferraz/Documents/Projects/toolchain/src/srldrvce/srldrvce.8xv
/Users/kaioferraz/Documents/Projects/toolchain/src/usbdrvce/usbdrvce.8xv
~~~

Transfer the program and matching libraries. On an OS supporting native CE
programs, launch Asm(prgmTIAICE), then enter 5246 and ENTER. Transfer alone does
not verify native launch. The Python model's stock-OS Mac demo remains a
separate program and transport.

## Main menu

There are three primary actions, with number keys 1–3 as shortcuts.
UP/DOWN changes selection, ENTER opens it, and CLEAR exits.

| Position | Action | Behavior |
| --- | --- | --- |
| 1 | Scan question | Continuous camera preview, capture and solve, then structured answer |
| 2 | History | Browse meaningful chat titles and reopen saved solutions |
| 3 | WiFi | Scan nearby networks, select one, enter its password, and connect |

### Scan question

The viewfinder repeatedly requests a fresh 160×120 RGB332 frame and scales it
to the 320×240 screen. Preview conversion occurs on XIAO; the calculator no
longer transfers and decodes a full-resolution JPEG for every displayed frame.
The wire format is 19,200 bytes per preview frame. Actual frame rate depends on
camera capture, XIAO conversion, and USB throughput and must be measured on
hardware.

A silent ten-second timeout starts only after the first visible frame.
There is no countdown. CLEAR leaves the preview without uploading a photo.
ENTER immediately opens the loading screen, finishes any in-progress USB
preview transfer, and submits one SCAN command. The actual question photo is
a fresh high-quality capture, distinct from the earlier preview frame.

The loading screen shows actual job stages and remains responsive. CLEAR
returns to the menu while an accepted scan continues on XIAO; the menu tells
the user to check History. The client never automatically resubmits the photo
under a new request ID.

The answer reader opens on **Answer**, with **Problem** and **Steps** alongside
it. LEFT/RIGHT switches sections, UP/DOWN scrolls by a wrapped line, and
ENTER or CLEAR returns. Titles, labels, units, exact values, approximations,
and worked steps come from the structured AI result. A result that could not
be persisted remains readable with a **Not saved** label. A request for a
clearer photo appears as a retake message, not as a fabricated solution.

### History

The list fetches five titles at a time, newest first, and only downloads a full
solution when it is opened. Chats are stored on XIAO, so network connectivity
is not needed to reopen a saved solution. The XIAO USB connection is required.
An unavailable history store is reported separately from an empty history.

### WiFi

The list shows detected network names, security type, and a compact relative
signal indicator. ENTER selects a network; 2nd rescans. Open networks connect
without a password prompt. Enterprise or other unsupported authentication
shows an advanced-configuration message.

Passwords are masked by default and support 8–63 printable ASCII characters:

- ALPHA cycles lowercase, uppercase, and number input.
- MODE opens a symbol picker, including spaces and punctuation.
- DEL erases the last character.
- 2nd toggles show/hide.
- ENTER authenticates; CLEAR returns.

The selected scan index and generation identify the network, preserving
networks whose names require display substitutions. Passwords are hex-framed
for transport, never rendered in normal masked mode, and wiped from local
working buffers after use. Hex framing is encoding, not encryption; the link
is the local USB connection.

## Wire and memory design

The native client sends TIAI V2 request lines and accepts TIAI/2 replies with
nonzero 16-bit request IDs. Only one request is in flight per client.
Diagnostics and old request IDs cannot satisfy a newer operation.

FRAME replies carry exactly 19,200 binary bytes. DOC replies carry at most
6,144 bytes, containing four NUL-terminated fields: title, problem, answer,
steps. Text fields are validated before rendering; title length is bounded.
Newlines and tabs in body fields are handled as text layout.

Interrupted binary responses are drained by their declared byte length.
Pixel bytes are never searched for line delimiters. Partial outgoing commands
are finished before cleanup so the next command cannot be appended to an old
one. Cleanup has a bounded timeout and recovers USB if framing cannot be
restored. Handshake is repeated on each USB connection.

The UI uses built-in GraphX fonts and eight palette colors, without image
assets or extra UI libraries. Menu navigation redraws only changed rows.
The former JPEG decoder remains in the repository for comparison fixtures
but is not referenced by the V2 app; link-time optimization removes it from
the executable.

## Verification

~~~sh
sh calculator-ce/tests/run-main-state.sh
.venv/bin/python -m unittest discover -s calculator-ce/tests -v
~~~

Fourteen native V2 checks exercise the production state machine with host
USB/key/clock shims and address/undefined-behavior sanitizers. They cover
request IDs, stale binary frames, interrupted transfers, partial writes,
timeouts, malformed lengths, document validation, password input and masking,
menu order, line scrolling, the silent preview timer, and capture only after
a visible frame. These tests do not establish physical USB performance,
network authentication, or AI correctness.

The retained decoder fixture suite compares 64 valid and invalid JPEG cases
against the previous renderer. It protects that reference code; the V2
preview path no longer uses it.

Physical launch, live preview, network join, AI completion, and history
persistence should be checked with the matching XIAO firmware. Current bench
evidence belongs in [CE-BENCH-LOG.md](../docs/CE-BENCH-LOG.md). Earlier images in
docs/assets/native-ui show the previous five-option UI and must not be used
as evidence for this three-option version.

## Downloaded toolchain bootstrap

The source checkout is v15.0-29-g7643f1a7
(7643f1a71e0d669f67dda22e8a4c38041812ce8a). Its converter tools, C runtime,
startup code, headers, and CE libraries were built locally. The compiler and
binutils use explicit symlinks to the existing prebuilt eZ80 Clang 19.1.0 and
GNU binutils 2.46. The all-C app does not depend on the source checkout's
unused libc++.

~~~sh
cd /Users/kaioferraz/Documents/Projects/toolchain
git submodule update --init --recursive tools/convbin tools/convfont tools/convimg
PATH="/Users/kaioferraz/Documents/Projects/ti84-ai/CEdev/bin:/Users/kaioferraz/Documents/Projects/ti84-ai/CEdev/binutils/bin:$PATH" \
make -j4 install SRCS='ce crt libc softfloat' \
  DESTDIR=/Users/kaioferraz/Documents/Projects/toolchain PREFIX=CEdev
~~~

The installed compiler/binutils links must remain valid.
