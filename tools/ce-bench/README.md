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
