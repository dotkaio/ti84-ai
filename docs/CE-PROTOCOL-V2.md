# CalculatorGPT native CE protocol v2

The calculator is the USB host. XIAO CE firmware is the CDC device.
The stock Mac relay and legacy TIAI/1 commands remain separate and compatible.
The new three-option native UI requires matching v2 firmware.

## Framing

A request is ASCII: `TIAI V2 <id> <verb> [arguments]\n`.
The whole command must fit 255 bytes before newline. IDs are decimal 1–65535.
A response line is `TIAI/2 <id> <kind> [payload]\n`, optionally
followed immediately by a declared number of binary bytes. No binary trailer
is sent. A leading blank line is permitted. Other diagnostic lines are ignored.

Only one request is in flight. Reply IDs are checked. Stale binary replies are
drained by length; arbitrary image bytes are never interpreted as protocol text.
CLEAR during a transfer drains it in the background, or resets the USB link
after a bounded timeout. Each new request ID invalidates mutation replay caches;
an immediate retry with the same ID returns the original capture job.

## Commands

| Request | Response |
|---|---|
| HELLO | OK CGPT2 |
| PREVIEW | FRAME 19200, then 160×120 RGB332 bytes |
| SCAN | JOB jobId |
| JOB_STATUS jobId | BUSY CAPTURE / ANALYZE / SAVE; DONE chatId; RETAKE text; ERR text |
| HCOUNT | COUNT count; creates a consistent newest-first title snapshot |
| HLIST index | CHAT chatId hexTitle from that snapshot |
| HOPEN chatId | DOC length, then four NUL-terminated fields |
| WSCAN | BUSY |
| WSCAN_STATUS | BUSY or COUNT generation count |
| WNET generation index | NET auth rssi hexSSID |
| WJOIN generation index hexPassword | BUSY |
| WSTATUS | BUSY; CONNECTED hexSSID; ERR text |

Every request can return ERR. Display payloads are bounded to 191 ASCII bytes.
Strings in hex preserve spaces and punctuation; an empty password is represented
by a single dash. Network auth values: 0 open, 1 personal, 2 advanced/unsupported.
Scan generation and selected index bind the exact SSID, BSSID, channel and security
type. SSID text displayed on the calculator is not used to reconstruct credentials.

## Preview and capture

RGB332 uses RRR GGG BB bits. The XIAO keeps its sensor in QQVGA preview mode and
decodes the JPEG there. The calculator scales the 19,200-byte sprite to its screen,
avoiding full-resolution JPEG decoding. Preview requests are continuous.

The silent ten-second viewfinder limit starts after the first displayed frame.
ENTER exits preview, drains an in-flight frame, then requests SCAN exactly once.
The XIAO restores the configured photo profile and captures a fresh full-quality
JPEG for the AI request. The preview is for framing; it is not the image uploaded.

The loading screen shows actual capture, analysis and save phases. CLEAR during
preview cancels capture. CLEAR during analysis returns to the menu while the
background job continues; the UI directs the user to History. There is no claim
that leaving the loading screen cancels the remote AI request.

## Structured solution and history

DOC contains title, recognized problem, final answer and worked steps, in that
order, each terminated by one NUL. Maximum wire length is 6144 bytes.
Individual maximum lengths are 64, 1024, 1024 and 3968 bytes. Newlines are permitted
outside the title; math is normalized to calculator-readable ASCII notation.
The AI response supplies both the title and solution in one request. Unreadable
images return RETAKE and do not create fabricated solution records.

History retains the newest 50 completed scans on XIAO LittleFS. Records carry a
versioned header, ID, length and CRC. Writes are verified before atomic rename;
old validated records are removed only after the new record is durable.
Existing nonblank storage is never automatically formatted. Only a verified
fully erased partition can be initialized. Interrupted temporary files and
corrupt records are preserved and their IDs are not reused.

DONE 0 means the solution is available in RAM but was not saved. HOPEN 0 retrieves
it while that result remains current; the calculator labels it "Not saved".
Successful records are available after reboot without an internet connection.

## WiFi

The list contains up to 16 strongest unique visible SSIDs. Scans and joins run
without blocking the USB command loop. The password editor supports lowercase,
uppercase, digits and printable symbols, with masking by default.

A personal-network password is saved only after association and DHCP succeed.
The SSID/password pair is committed as one NVS record. Existing settings survive
a failed join; Gateway, camera and debug settings are preserved. Saved WiFi is
reconnected at CE firmware startup. WiFi authentication does not require an AI
Gateway key. Open networks require no password. Enterprise authentication is unsupported by this menu. Hidden SSIDs can be
entered manually in the existing configuration portal.

## Verification

Run `sh tools/test_ce_v2.sh` for host protocol, WiFi, scan/history and native
transport/UI checks. These tests use platform mocks and do not establish physical
USB throughput, radio authentication or model accuracy. Build the native program
with the downloaded CE toolchain and compile `xiao_esp32s3_ce` firmware before
hardware tests. Transfer and launch are distinct checks.
