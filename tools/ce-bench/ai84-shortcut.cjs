#!/usr/bin/env node
'use strict';

// Run in the foreground on the USB bench Mac. See --help for capture order.
const fs = require('node:fs');
const path = require('node:path');
const { fork } = require('node:child_process');
const { createHash } = require('node:crypto');
const { setTimeout: delay } = require('node:timers/promises');

const usage = [
  'Usage: node ai84-shortcut.cjs --home [REFERENCE_DIR] | --menu-only',
  'Custom marker: node ai84-shortcut.cjs MARKER.bmp SELECTION.bmp SELECT_KEYS [BENCH_DIR] [--linked [--refresh DIR]] [--once]',
  'Home mode uses built-in 5246 templates, or home-5246.bmp and home-ai84.bmp in REFERENCE_DIR.',
  'Custom marker mode uses the supplied exact result and selection captures.',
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
  const phases = Array.isArray(reference) ? reference : [reference];
  for (let i = 0; i < 12; i++) {
    const captured = bodyPixels(await captureScreen(calc));
    if (phases.some(phase => phase.equals(captured))) return;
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
    if (job.kind === 'install') {
      const reference = fs.readFileSync(path.join(job.bench,'ai84-refs','marker.bmp'));
      const screen = await captureScreen(calc);
      if (!require('./stock-preview.cjs').normalScreen(screen, reference)) throw Error('Installation requires normal mode.');
      await prepareRefresh(job.refreshDir, job.bench)(calc);
      return true;
    }
    if (job.kind === 'service') {
      const current = await captureScreen(calc);
      if (signature(current) !== job.signature) return false;
      return require('./ai84-link.cjs').createLinkHandler(job.bench)(calc, current);
    }
    if (job.kind !== 'launch') throw Error('Unknown USB job.');
    const markerBmp = fs.readFileSync(job.markerFile);
    if (!require('./stock-preview.cjs').normalScreen(await captureScreen(calc),markerBmp))
      throw Error('Normal calculator status could not be verified.');
    const markerBody = bodyPixels(markerBmp);
    const selectionBody = bodyPixels(fs.readFileSync(job.selectionFile));
    const marker = job.home ? cursorPhases(markerBody, 2) : markerBody;
    const selection = job.home ? cursorPhases(selectionBody, 98) : selectionBody;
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
    const timer = setTimeout(stop, job.kind === 'capture' ? 16000 : job.kind === 'service' ? 240000 : 65000);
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
  let initialCapture = true;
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
      // An explicit camera request may already be waiting when the bench starts.
      // A later USB reconnect must not replay a previously handled action.
      if (firstFrame && !(initialCapture && (options.menuOnly || options.home) && action === 'take-photo')) heldAction = action;
      if (action !== heldAction && action) {
        // A fresh worker revalidates this exact request before dispatching.
        // Failure of any mutating job is terminal, since its outcome can be uncertain.
        const outcome = await run({ kind: 'service', bench, signature: signature(bmp) });
        // A finished viewer consumed the opening request. The user may already
        // have selected Take Picture again before the next USB sample.
        heldAction = outcome === 'camera-finished' ? undefined : action;
      } else {
        heldAction = action;
      }
    }
    initialCapture = false;
    firstFrame = false;
    if (options.menuOnly) { await pause(450); continue; }
    if (differsBeyondOneCell(screen, marker)) {
      // Home mode requires a cleared entry line or a prefix of 5246 on it.
      // A menu closed over an old calculator result must never arm the shortcut.
      armed = !options.homeEntries || options.homeEntries.some(entry => entry.equals(screen));
      hits = 0;
    } else if (armed && (options.markerPhases || [marker]).some(phase => screen.equals(phase)) && ++hits >= 2) {
      await run({ kind: 'launch', bench, keys: options.keys, refreshDir,
        markerFile: options.markerFile, selectionFile: options.selectionFile, home: options.home });
      refreshDir = undefined;
      console.log('Verified the AI84 selection and sent ENTER.');
      if (once) return;
      armed = false; hits = 0;
    }
    // Vary spacing slightly so a steady blink cannot hide the template indefinitely.
    await pause((options.home ? 450 : 1300) + Math.floor(Math.random() * 350));
  }
}
function linkedActions(bench) {
  const { templates, actionFor } = require('./ai84-link.cjs');
  const read = name => fs.readFileSync(path.join(bench, 'ai84-refs', name + '.bmp'));
  const refs = templates(read('marker'), read('request'));
  return bmp => actionFor(bmp, refs);
}

// The home entry cursor blinks in a fixed 10 x 14 cell on the third row.
// Accept exactly the two observed phases; every other pixel must still match.
function cursorPhases(body, x) {
  const alt = Buffer.from(body);
  const phase = body[47 * width * 3 + x * 3];
  if (phase !== 0 && phase !== 255) return [body];
  for (let y = 47; y <= 60; y++) {
    const start = (y * width + x) * 3;
    if (!body.subarray(start, start + 30).every(value => value === phase)) return [body];
    alt.fill(255 - phase, start, start + 30);
  }
  return [body, alt];
}

function homeEntryScreens(marker) {
  const screens = [];
  for (let digits = 0; digits <= 4; digits++) {
    const entry = Buffer.alloc(marker.length, 255);
    const edge = digits * 12;
    for (let y = 0; y <= 20; y++) {
      const start = y * width * 3;
      marker.copy(entry, start, start, start + edge * 3);
    }
    screens.push(entry);
    const cursor = Buffer.from(entry);
    for (let y = 7; y <= 20; y++) {
      const start = (y * width + edge + 2) * 3;
      cursor.fill(0, start, start + 30);
    }
    screens.push(cursor);
  }
  return screens;
}

function homeOptions(referenceDir) {
  const dir = referenceDir || path.join(__dirname, 'ai84-refs');
  const markerFile = path.resolve(dir, 'home-5246.bmp');
  const selectionFile = path.resolve(dir, 'home-ai84.bmp');
  const reference = fs.readFileSync(path.join(__dirname, 'ai84-refs', 'marker.bmp'));
  const marker = fs.readFileSync(markerFile);
  const selection = fs.readFileSync(selectionFile);
  const { normalScreen } = require('./stock-preview.cjs');
  if (![marker, selection].every(screen => normalScreen(screen, reference)) ||
      !differsBeyondOneCell(bodyPixels(marker), bodyPixels(selection))) {
    throw Error('Expected distinct normal-mode home result and prgmAI84 selection captures.');
  }
  // TI-OS k_Exec inserts prgm; the four subsequent keys spell AI84.
  // The worker verifies the resulting command on the LCD before sending ENTER.
  return { bench: __dirname, home: true, marker: bodyPixels(marker), markerFile, selectionFile,
    markerPhases: cursorPhases(bodyPixels(marker), 2), homeEntries: homeEntryScreens(bodyPixels(marker)), keys: [0xda, 0x9a, 0xa2, 0x96, 0x92], identify: linkedActions(__dirname) };
}
async function main(argv) {
  if (argv[0] === '--install' && argv.length === 2) {
    await runJob({kind:'install',bench:__dirname,refreshDir:path.resolve(argv[1])});
    console.log('Installed AIKEY and AI84.');
    return;
  }
  if (argv.length === 1 && argv[0] === '--menu-only') {
    console.log('Listening for AI84. Open AIKEY and press 5246 ENTER.');
    return watch({bench:__dirname,menuOnly:true,identify:linkedActions(__dirname)});
  }
  if (argv[0] === '--home' && argv.length <= 2) {
    let options;
    try { options = homeOptions(argv[1]); }
    catch (error) {
      console.warn('Home shortcut unavailable:', error.message, 'Open AIKEY for 5246 ENTER.');
      return watch({bench:__dirname,menuOnly:true,identify:linkedActions(__dirname)});
    }
    console.log('Listening on the home screen. Press CLEAR, then 5246 ENTER.');
    return watch(options);
  }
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
  console.log('Waiting for a fresh match to the supplied home-screen marker.');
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
module.exports = { bodyPixels, differsBeyondOneCell, parseKeys, prepareRefresh, watch, runJob, signature, homeOptions };
