#!/usr/bin/env node
'use strict';

// Run in the foreground on the USB bench Mac. See --help for capture order.
const fs = require('node:fs');
const path = require('node:path');
const { fork } = require('node:child_process');
const { createHash } = require('node:crypto');
const { setTimeout: delay } = require('node:timers/promises');

const usage = [
  'Usage: node ai84-shortcut.cjs MARKER.bmp SELECTION.bmp SELECT_KEYS [BENCH_DIR] [--linked [--refresh DIR]] [--once]',
  'MARKER.bmp: clear the idle home screen, type 84.84 and press ENTER, then capture.',
  'SELECTION.bmp: from that marker screen, select AI84 and capture prgmAI84 before ENTER.',
  'SELECT_KEYS: comma-separated verified USB navigation codes, excluding the final execute key.',
  'BENCH_DIR: directory containing calculator.cjs (defaults to this script’s directory).',
  '--linked enables the local AI84 request handler. --once exits after one shortcut launch.',
  '--refresh DIR sends the named AIKEY.8xp and AI84.8xp once, on the first confirmed shortcut.',
  'Start the watcher before entering the marker. Ctrl-C stops it.'
].join('\n');

const width = 320, height = 240;
function bodyPixels(bmp) {
  if (bmp.length !== 54 + width * height * 3 || bmp.toString('ascii', 0, 2) !== 'BM' ||
      bmp.readUInt32LE(10) !== 54 || bmp.readInt32LE(18) !== width ||
      bmp.readInt32LE(22) !== -height || bmp.readUInt16LE(28) !== 24) {
    throw Error('Expected an original top-down 320×240 USB screen capture from calculator.cjs');
  }
  // Skip the status bar (battery, link, busy indicator). Preserve all content rows.
  return bmp.subarray(54 + 30 * width * 3);
}

// Blinking cursors do not arm the shortcut when it starts on a marker that already exists.
// A match itself always requires exact pixel equality with a trusted bench capture.
function differsBeyondOneCell(a, b) {
  if (a.length !== b.length) throw Error('Reference dimensions differ');
  let xmin = width, xmax = -1, ymin = height, ymax = -1;
  for (let i = 0; i < a.length; i += 3) {
    if (a[i] === b[i] && a[i + 1] === b[i + 1] && a[i + 2] === b[i + 2]) continue;
    const pos = i / 3, x = pos % width, y = Math.floor(pos / width);
    xmin = Math.min(xmin, x); xmax = Math.max(xmax, x);
    ymin = Math.min(ymin, y); ymax = Math.max(ymax, y);
    if (xmax - xmin + 1 > 16 || ymax - ymin + 1 > 22) return true;
  }
  return false;
}

function parseKeys(s) {
  const tokens = s.split(',');
  if (tokens.length < 1 || tokens.length > 10 ||
      tokens.some(v => !/^(0x[\da-f]+|[0-9]+)$/i.test(v) || +v < 1 || +v > 255)) {
    throw Error('Pass 1–10 verified USB key codes separated by commas');
  }
  return tokens.map(Number);
}
async function waitForScreen(calc, captureScreen, reference, pause, message) {
  for (let i = 0; i < 12; i++) {
    if (bodyPixels(await captureScreen(calc)).equals(reference)) return;
    await pause(150);
  }
  throw Error(message);
}
function prepareRefresh(directory, benchDir) {
  const { tifiles } = require(require.resolve('ticalc-usb', { paths: [benchDir] }));
  const programs = ['AIKEY', 'AI84'].map(name => {
    const bytes = fs.readFileSync(path.join(directory, name + '.8xp'));
    const file = tifiles.parseFile(new Uint8Array(bytes));
    if (!tifiles.isValid(file) || file.entries?.length !== 1 ||
        file.entries[0].type !== 5 || file.entries[0].name !== name) {
      throw Error('Invalid stock TI-BASIC program for refresh: ' + name);
    }
    return file;
  });
  return async calc => {
    if (!programs.every(file => calc.canReceive(file))) throw Error('Calculator cannot receive the refresh files.');
    for (const program of programs) await calc.sendFile(program);
  };
}
async function launch(calc, captureScreen, keys, selection, pause) {
  for (const key of keys) { await calc.pressKey(key); await pause(180); }
  await waitForScreen(calc, captureScreen, selection, pause,
    'Selection differs from the AI84 reference. Inspect the calculator before continuing.');
  await calc.pressKey(5);
}
// Content rows 1–7 include the request title, name and both machine-readable
// markers. Scope the fingerprint to those rows to exclude the home cursor.
function signature(bmp) {
  return createHash('sha256').update(bodyPixels(bmp).subarray(0, 7 * 20 * width * 3)).digest('hex');
}

async function usbJob(job) {
  const { withCalculator, captureScreen } = require(path.join(job.bench, 'calculator.cjs'));
  return withCalculator(async calc => {
    if (job.kind === 'capture') return captureScreen(calc);
    if (job.kind === 'service') {
      const current = await captureScreen(calc);
      if (signature(current) !== job.signature) return false;
      return require('./ai84-link.cjs').createLinkHandler(job.bench)(calc, current);
    }
    if (job.kind !== 'launch') throw Error('Unknown USB job.');
    const marker = bodyPixels(fs.readFileSync(job.markerFile));
    const selection = bodyPixels(fs.readFileSync(job.selectionFile));
    await waitForScreen(calc, captureScreen, marker, delay,
      'The home screen changed before the shortcut could launch.');
    if (job.refreshDir) {
      await prepareRefresh(job.refreshDir, job.bench)(calc);
      await waitForScreen(calc, captureScreen, marker, delay,
        'Programs transferred, but the marker screen changed. Check the calculator.');
    }
    await launch(calc, captureScreen, job.keys, selection, delay);
    return true;
  });
}

function runJob(job) {
  return new Promise((resolve, reject) => {
    const worker = fork(__filename, ['--usb-worker'], { serialization: 'advanced',
      stdio: ['ignore', 'inherit', 'inherit', 'ipc'] });
    let result;
    const stop = () => worker.kill('SIGTERM');
    const timer = setTimeout(stop, job.kind === 'capture' ? 16000 : job.kind === 'launch' ? 65000 : 240000);
    process.once('exit', stop);
    worker.on('message', value => { result = value; });
    worker.once('error', reject);
    worker.once('exit', (code, signal) => {
      clearTimeout(timer);
      process.off('exit', stop);
      if (code === 0 && result?.ok) resolve(result.value);
      else reject(Error(result?.error || 'USB worker ended ' + (signal || code)));
    });
    worker.send(job);
  });
}

async function watch(options, run = runJob, pause = delay) {
  const { marker, bench, identify, once } = options;
  let armed = false, hits = 0, failures = 0, heldAction, firstFrame = true;
  let refreshDir = options.refreshDir;
  for (;;) {
    let bmp;
    try {
      bmp = await run({ kind: 'capture', bench });
      bodyPixels(bmp);
    } catch (error) {
      // No keys, file writes or requests take place in an idle capture job.
      failures++;
      if (failures === 1) console.warn('USB capture unavailable. Waiting for the TI-84:', error.message);
      armed = false; hits = 0; firstFrame = true;
      await pause(Math.min(30000, 1500 * 2 ** Math.min(failures, 5)));
      continue;
    }
    if (failures) { console.log('TI-84 capture resumed. Waiting for a fresh shortcut or request.'); failures = 0; }
    const screen = bodyPixels(bmp);
    if (identify) {
      const action = identify(bmp);
      if (firstFrame) heldAction = action;
      if (action !== heldAction && action) {
        // A fresh worker revalidates this exact request before dispatching.
        // Failure of any mutating job is terminal, since its outcome can be uncertain.
        await run({ kind: 'service', bench, signature: signature(bmp) });
      }
      heldAction = action;
    }
    firstFrame = false;
    if (differsBeyondOneCell(screen, marker)) {
      armed = true; hits = 0;
    } else if (armed && screen.equals(marker) && ++hits >= 2) {
      await run({ kind: 'launch', bench, keys: options.keys, refreshDir,
        markerFile: options.markerFile, selectionFile: options.selectionFile });
      refreshDir = undefined;
      console.log('Verified the AI84 selection and sent ENTER.');
      if (once) return;
      armed = false; hits = 0;
    }
    // Vary spacing slightly so a steady blink cannot hide the template indefinitely.
    await pause(1300 + Math.floor(Math.random() * 350));
  }
}
async function main(argv) {
  if (argv.includes('--help')) { console.log(usage); return; }
  const args = argv.filter(a => a !== '--once' && a !== '--linked');
  const refreshAt = args.indexOf('--refresh');
  let refreshDir;
  if (refreshAt >= 0) {
    refreshDir = args[refreshAt + 1];
    if (!argv.includes('--linked') || !refreshDir || refreshDir.startsWith('--')) throw Error(usage);
    args.splice(refreshAt, 2);
  }
  if (args.length < 3 || args.length > 4 || args.some(a => a.startsWith('--'))) throw Error(usage);
  const [markerFile, selectionFile, keyList, bench = __dirname] = args;
  const marker = bodyPixels(fs.readFileSync(markerFile));
  const selection = bodyPixels(fs.readFileSync(selectionFile));
  if (!differsBeyondOneCell(marker, selection)) throw Error('The reference screens must be distinct');
  const benchDir = path.resolve(bench);
  const options = { marker, bench: benchDir, keys: parseKeys(keyList), once: argv.includes('--once'),
    markerFile: path.resolve(markerFile), selectionFile: path.resolve(selectionFile),
    refreshDir: refreshDir && path.resolve(refreshDir) };
  if (argv.includes('--linked')) {
    const { templates, actionFor } = require('./ai84-link.cjs');
    const refPath = path.join(benchDir,'ai84-refs','request.bmp');
    const refs = templates(fs.readFileSync(markerFile), fs.existsSync(refPath) ? fs.readFileSync(refPath) : undefined);
    options.identify = bmp => actionFor(bmp, refs);
  }
  console.log('AI84 shortcut is waiting. On the idle home screen press CLEAR, then 8 4 . 8 4 ENTER.');
  await watch(options);
}
if (require.main === module && process.argv[2] === '--usb-worker' && process.send) {
  process.once('disconnect', () => process.exit(1));
  process.once('message', async job => {
    let reply;
    try { reply = { ok: true, value: await usbJob(job) }; }
    catch (error) { reply = { ok: false, error: error.message }; }
    process.send(reply, () => process.exit(reply.ok ? 0 : 1));
  });
} else if (require.main === module) {
  main(process.argv.slice(2)).then(() => process.exit(0)).catch(error => {
    console.error(error.message + '\nWatcher stopped. Check the calculator screen before restarting.');
    process.exit(1);
  });
}
module.exports = { bodyPixels, differsBeyondOneCell, parseKeys, prepareRefresh, watch, runJob, signature };
