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

With the relay running, press **CLEAR** at the home prompt, pause on the empty screen, then press **5 2 4 6 ENTER**. The Mac verifies the result and opens AI84. You can also select **PRGM → EXEC → AIKEY** and enter the same sequence.

Select **Take Picture**. The Mac requests a fresh JPEG from the XIAO each time. The calculator shows that frame in its 266 × 165 picture area with two key hints. **ENTER** saves the original JPEG on the Mac, immediately sends that exact frame to the configured AI Gateway, and opens the response on the calculator automatically. **Ask about photo** remains available to retry the last saved image. **CLEAR** returns to AI84 immediately. If you leave the frame open, the calculator returns to AI84 after ten seconds without showing a countdown. The ten seconds begin when the image appears. Opening the camera and transferring its JPEG happen separately. The viewfinder and local capture work without a Gateway account; solving requires the configured AI Gateway key. CLEAR and timeout do not send an image.

The relay allocates an unused calculator picture slot in flash archive and a small RAM viewer named AICAMV8 followed by the slot number. It verifies an existing viewer before reuse. After capture or cancel, the Mac attempts to remove the session picture only when its contents still match the displayed frame. A confirmed capture saves the JPEG before this cleanup. If a session is interrupted, its picture may remain on the calculator. The relay requires the reference normal status bar and an explicit AI84 request. The stock home shortcut requires the Mac relay. Its built-in references are USB captures of the complete 5246 result and the resulting program command on a regular Plus CE running OS 5.1.5.0019. The watcher accepts either cursor phase and checks all remaining content pixels. If the LCD layout differs, AIKEY remains available. To calibrate a different layout, use `calculator.cjs` to capture the result after typing 5246 and pressing ENTER at a cleared home screen as `home-5246.bmp`. From that same screen insert `prgmAI84` without running it and capture `home-ai84.bmp` in the same directory. Verify both captures visually, then use `node ai84-shortcut.cjs --home DIRECTORY`. Run only one relay or capture process at a time.

Chat history is a snapshot of up to 50 completed exchanges in `~/Library/Application Support/AI84/history.json`. Ask confirms use of the stock Str9 variable before accepting a question. Saved-photo math requests use the configured Mac Gateway account. The offline build offers the menu and embedded history. Build it with `uv run --no-project --with tivars python build_ai84.py --out /tmp/ai84-offline`.

The native **TIAICE** program connects directly to the XIAO over USB OTG and requires a CE environment that supports native programs. **Take Picture** requests successive JPEGs, decodes a 160 × 120 color preview and scales it to the full 320 × 240 LCD. **ENTER** requests a fresh photo for the existing solve action. **CLEAR** returns to the menu. The first visible frame starts a silent ten-second timeout. If the viewer closes during a transfer, the program drains the remaining frame in the background. The next action can reuse a healthy USB connection.
