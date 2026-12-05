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

## AI84 keyboard shortcut on the USB bench

From this directory on the Mac, run `bash ai84-bench.sh`. The stock calculator and Mac remain connected over USB. From the idle home screen press CLEAR, type `84.84`, then press ENTER. The foreground bridge checks the screen against reference captures from this CE in NORMAL FLOAT AUTO REAL RADIAN MP, selects AI84 and verifies the pending program name before execution. Keep the stock display settings and AI84 first in EXEC. Stop the bridge with Ctrl-C. It examines USB screen frames locally while active.

The bridge refreshes its two programs AI84 and AIKEY on the first recognized shortcut. Within AI84, use physical ↑/↓ to select, ENTER to open, and CLEAR to return. To launch without the Mac, open AIKEY from PRGM → TI-Basic → EXEC, then press LEFT, RIGHT, ENTER in sequence. The keypad-only launcher must already be running. The stock home-screen arithmetic shortcut sets Ans to 84.84.

Chat history lets you select an exchange and page through its question and answer. History on the calculator is a snapshot. The Mac keeps up to 50 completed exchanges locally in ~/Library/Application Support/AI84/history.json. Restart the bridge and use the home shortcut to load a fresh snapshot after using the phone bench. Older sessions without recorded questions and answers are unavailable.

In linked mode, Ask confirms use of the stock Str9 variable before accepting your question. The bridge uses the XIAO's existing serial firmware for supported actions and places the response in AIMSG on the stock calculator. Open AIMSG from PRGM → TI-Basic → EXEC after a request, then press CLEAR to return to AI84. AI84, AIKEY and AIMSG are reserved for this bench. Camera and Wi-Fi actions need a connected XIAO. Asking about a saved photo uses the configured Mac Gateway account to solve printed math. Forget WiFi reports that the current firmware lacks that operation. The offline build provides the menu and any embedded history.

For a fresh offline build: `uv run --no-project --with tivars python build_ai84.py --out /tmp/ai84-offline`. Add `--history path/to/history.json` for previously recorded exchanges. Transfer each generated .8xp using transfer-result.cjs while the calculator is idle. The first build caches the tivars dependency needed by the foreground bench.
