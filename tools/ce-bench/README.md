# Mac USB math bench

Use this workflow with the XIAO and the stock TI-84 Plus CE Python connected separately to the Mac over USB. It is the bench path, with no calculator OS update or hotspot needed. Node.js 22 or newer, Python with `tivars`, and a Vercel AI Gateway key in `AI_GATEWAY_API_KEY` are required. Run commands from the repository root.

```sh
npm ci --prefix tools/ce-bench
```

Use the [USB camera preview tool](../usb_camera_preview.py) to inspect the frame, or start with a clean public exercise image. Crop to one equation before the vision request. With the preview server running, its frame endpoint provides a JPEG.

```sh
curl --fail http://127.0.0.1:8765/frame.jpg -o /tmp/equation.jpg
node tools/ce-bench/math-image.cjs /tmp/equation.jpg
```

Check the transcription and exact result before displaying it. Use a new program name to preserve existing calculator programs. The display page accepts up to two lines per section, 26 characters per line. Use capital letters for labels and ASCII math notation.

```sh
uv run --no-project --with tivars python tools/build_ce_math_result.py \
  --name MATHDEMO --output /tmp/MATHDEMO.8xp \
  --problem 'INT FROM -1 TO 2' --problem '(X^2-3X) DX' \
  --answer=-3/2 --step 'F=X^3/3-(3/2)X^2' --step 'F(2)-F(-1)=-3/2'

node tools/ce-bench/transfer-result.cjs /tmp/MATHDEMO.8xp
```

On the calculator, use **PRGM → TI-Basic → EXEC**. Select **MATHDEMO** and press **ENTER** to run it. This program clears the visible home screen to draw the result page. To capture the physical TI-84 display, run:

```sh
node tools/ce-bench/calculator.cjs /tmp/ti84-screen.bmp
```

The `phone.cjs` prototype demonstrates a separate one-shot LAN request. It takes the Mac's local IP and a destination for its temporary pairing QR code. It expects the TI-84 to be on an idle home screen. It sends a short alphabetic preview through USB key events and keeps the Gateway key on the Mac. The request itself was verified from the Mac. A request originating on the phone is a separate check.

## AI84 camera on the stock Plus CE and CE Python

Connect the Plus CE or CE Python and the XIAO ESP32-S3 to the same Mac. On the calculator, leave the normal home screen idle. From this directory run `bash ai84-bench.sh --install` to install the two reserved bench programs AIKEY and AI84 and start the relay. For later sessions use `bash ai84-bench.sh`. The install prepares the Python dependencies using uv. The relay runs locally in the foreground until Ctrl-C.

With the relay running, press **CLEAR** at the stock home prompt. Pause on the empty screen, then press **5 2 4 6 ENTER**. The Mac checks the result and verifies the inserted `prgmAI84` command on the LCD before opening the menu. Select **Take Picture**. An alternate entry point is **PRGM → EXEC → AIKEY**, followed by **5 2 4 6 ENTER**. The Mac reads successive JPEGs from the XIAO and fills the stock 266 × 165 color picture area, cropping to fit. The calculator's OS status bar and margins remain visible. The preview has no countdown; ENTER saves the currently displayed original JPEG on the Mac and CLEAR cancels. The relay stops requesting frames 10 seconds after the first frame is displayed (startup is separately bounded) and returns to the menu after the last stock TI-BASIC handoff. USB transfer latency may delay the final handoff; this is not a seamless video stream. To use a saved photo, select Ask about photo. Preview and capture work without a Gateway account.

The relay allocates an unused calculator picture slot in flash archive and a small RAM viewer named AICAMV5 followed by the slot number. It verifies an existing viewer before reuse. After capture or cancel, the Mac attempts to remove the session picture only when its contents still match the displayed frame. A confirmed capture saves the JPEG before this cleanup. If a session is interrupted, its picture may remain on the calculator. The relay requires the reference normal status bar and an explicit AI84 request. The stock home shortcut requires the Mac relay. Its built-in references are USB captures of the complete 5246 result and the resulting program command on a regular Plus CE running OS 5.1.5.0019. The watcher accepts either cursor phase and checks all remaining content pixels. If the LCD layout differs, AIKEY remains available. To calibrate a different layout, use `calculator.cjs` to capture the result after typing 5246 and pressing ENTER at a cleared home screen as `home-5246.bmp`. From that same screen insert `prgmAI84` without running it and capture `home-ai84.bmp` in the same directory. Verify both captures visually, then use `node ai84-shortcut.cjs --home DIRECTORY`. Run only one relay or capture process at a time.

Chat history is a snapshot of up to 50 completed exchanges in `~/Library/Application Support/AI84/history.json`. Ask confirms use of the stock Str9 variable before accepting a question. Saved-photo math requests use the configured Mac Gateway account. The offline build offers the menu and embedded history. Build it with `uv run --no-project --with tivars python build_ai84.py --out /tmp/ai84-offline`.

The separate native TIAICE build talks directly to the XIAO over USB OTG. It needs a CE environment that supports native programs. Its Take Picture view repeatedly requests JPEGs from the existing XIAO firmware, decodes a 160 × 120 color thumbnail and displays it at 2× across the 320 × 240 LCD. ENTER requests a fresh photo using the existing solve action. CLEAR or a silent 10-second deadline closes the viewfinder. If timeout interrupts a USB frame, reconnect the XIAO before the next request.
