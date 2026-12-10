'use strict';
const fs = require('node:fs/promises');
const { existsSync } = require('node:fs');
const path = require('node:path');
const os = require('node:os');
const crypto = require('node:crypto');
const { promisify } = require('node:util');
const run = promisify(require('node:child_process').execFile);
const delay = require('node:timers/promises').setTimeout;
const { performance } = require('node:perf_hooks');
const PREVIEW_TIMEOUT_MS = 10_000;
const { readVariable, receive } = require('./ai84-read-string.cjs');
const { dispatch } = require('./ai84-dispatch.cjs');

// Only accept the known normal CE status bar, excluding battery and USB activity.
function normalScreen(screen, reference) {
  if (screen.length !== 230454 || reference.length !== screen.length) return false;
  for (let y = 0; y < 27; y++) {
    let start = 54 + y * 960;
    if (!screen.subarray(start, start + 120).equals(reference.subarray(start, start + 120))) return false;
  }
  return true;
}

async function directory(calc) {
  const usb = calc._d, names = new Set();
  await usb.send({type:9, data:[0,0,0,1,0,2,0,1,0,1,0,1,1]});
  for (let i = 0; i < 4096; i++) {
    const {kind,body} = await receive(usb,[10,0xdd00]);
    if (kind === 0xdd00) return names;
    if (body[0] !== 0 || !body[1]) throw Error('Unrecognized TI directory entry.');
    const end = 2 + body[1];
    if (end+12 > body.length || body[end] !== 0 || body.readUInt16BE(end+1) !== 1 ||
        body.readUInt16BE(end+3) !== 2 || body[end+5] || body.readUInt16BE(end+6) !== 4)
      throw Error('Could not verify the calculator directory.');
    let name = body.subarray(2,end).toString('latin1');
    const type = body[end+11];
    if (type === 7 && !/^Pic[0-9]$/i.test(name)) {
      if (body[1] !== 2 || body[2] !== 0x60 || body[3] > 9)
        throw Error('Could not identify an existing picture slot.');
      name = 'Pic' + ((body[3]+1)%10);
    }
    names.add(name.toUpperCase());
  }
  throw Error('Calculator directory exceeds the scan limit.');
}

// CE color pictures require the CE owner product ID (0x0f); the generic
// sender advertises a monochrome TI-84 owner. Consume error replies as well
// as acknowledgements so the next LCD read can use the same USB session.
async function sendPicture(calc, entry, slot) {
  const usb = calc._d, name = Buffer.from('Pic' + slot, 'ascii');
  const size = Buffer.alloc(4);
  size.writeUInt32BE(entry.data.length);
  const attrs = [0,3, 0,2,0,4,0xf0,0x0f,0,7, 0,3,0,1,1,
                 0,8,0,4,0,0,0,entry.attributes.version];
  await usb.send({type:11,data:[0,name.length,...name,0,...size,1,...attrs]});
  await receive(usb,0xaa00);
  await usb.send({type:13,data:Array.from(entry.data)});
  await receive(usb,0xaa00);
  await usb.send({type:0xdd00,data:[]});
}

function pictureClaim(slot, data) {
  return {slot, length:data.length, sha256:crypto.createHash('sha256').update(data).digest('hex')};
}

async function pendingPicturePath(calc) {
  // TI's Main Part ID distinguishes the Python and regular CE, even when USB
  // supplies no serial string. Keep the hardware ID out of logs and filenames.
  await calc._d.send({type:7, data:[0, 1, 0, 3]});
  const value = await receive(calc._d, 8);
  if (value.length !== 12 || !value.subarray(0,7).equals(Buffer.from([0,1,0,3,0,0,5])) ||
      !value.subarray(8).some(Boolean)) throw Error('Could not identify this calculator for picture cleanup.');
  const key = crypto.createHash('sha256').update(value.subarray(7)).digest('hex');
  return path.join(os.homedir(),'Library','Application Support','AI84','pending-pictures',key+'.json');
}

async function rememberPicture(file, claim) {
  const parent = path.dirname(file);
  await fs.mkdir(parent, {recursive:true, mode:0o700});
  const tmp = path.join(parent, '.' + crypto.randomUUID());
  const descriptor = await fs.open(tmp, 'wx', 0o600);
  try {
    try {
      await descriptor.writeFile(JSON.stringify(claim));
      await descriptor.sync();
    } finally { await descriptor.close(); }
    // Publish a complete record without ever replacing another session's claim.
    await fs.link(tmp, file);
    const dir = await fs.open(parent, 'r');
    try { await dir.sync(); } finally { await dir.close(); }
  } finally { await fs.rm(tmp, {force:true}); }
}

async function removeClaimedPicture(calc, claim) {
  const variable = 'Pic' + claim.slot;
  const current = await readVariable(calc, variable, 7);
  if (claim.length !== current.length || claim.sha256 !== pictureClaim(claim.slot, current).sha256) return false;
  const name = Buffer.from(variable, 'ascii');
  // TiLP's del_var uses DATATYPE, not the VAR_TYPE used by sendPicture.
  // An empty destination deletes the matched picture, honoring protection.
  await calc._d.send({type:0x10, data:[
    0, name.length, ...name, 0, 0, 1, 0, 0x11, 0, 4, 0xf0, 0x0b, 0, 7, 0, 0, 0, 0, 0
  ]});
  await receive(calc._d, 0xaa00);
  return true;
}

// Older bench clients pass the bytes they just sent.
async function removeSessionPicture(calc, slot, expected) {
  return removeClaimedPicture(calc, pictureClaim(slot, expected));
}

async function reclaimPendingPicture(calc, file, names) {
  let stored;
  try { stored = await fs.readFile(file, 'utf8'); }
  catch (error) { if (error.code === 'ENOENT') return; throw error; }
  const claim = JSON.parse(stored);
  if (!Number.isInteger(claim?.slot) || claim.slot < 0 || claim.slot > 9 ||
      !Number.isInteger(claim.length) || claim.length < 2 || claim.length > 65535 ||
      !/^[a-f0-9]{64}$/.test(claim.sha256)) throw Error('Invalid pending picture record.');
  const key = 'PIC' + claim.slot;
  if (names.has(key)) {
    if (await removeClaimedPicture(calc, claim)) {
      if ((await directory(calc)).has(key)) throw Error('Calculator still lists its temporary picture.');
      names.delete(key);
    } else {
      console.warn('AI84 preserved a changed picture in Pic' + claim.slot + '.');
    }
  }
  await fs.unlink(file);
}

async function savePhoto(jpeg) {
  const dest = path.join(os.homedir(),'Library','Application Support','AI84');
  await fs.mkdir(dest, {recursive:true, mode:0o700});
  const copy = path.join(dest, '.photo-' + crypto.randomUUID());
  try {
    const file = await fs.open(copy, 'wx', 0o600);
    try {
      await file.writeFile(await fs.readFile(jpeg));
      await file.sync();
    } finally { await file.close(); }
    await fs.rename(copy, path.join(dest, 'last-photo.jpg'));
    const directory = await fs.open(dest, 'r');
    try { await directory.sync(); } finally { await directory.close(); }
  } finally { await fs.rm(copy, {force:true}); }
}

// The two white keycaps sit on an opaque black footer in every preview. Match
// the bars above and below the lettering, independently of the photo or OS theme.
function isViewfinder(bmp) {
  if (bmp.length !== 230454) return false;
  function gray(x, y, expected) {
    const p = 54 + (y * 320 + x) * 3;
    return bmp[p] === expected && bmp[p + 1] === expected && bmp[p + 2] === expected;
  }
  for (let left = 24; left <= 30; left++) {
    for (let top = 188; top <= 199; top++) {
      if (![2, 60, 100, 200, 263].every(x => gray(left + x, top, 0))) continue;
      if (![12, 40, 144, 172].every(x => gray(left + x, top + 2, 255) &&
                                            gray(left + x, top + 15, 255))) continue;
      if ([4, 49, 120, 135, 182, 258].every(x => gray(left + x, top + 2, 0))) return true;
    }
  }
  return false;
}

async function preview(calc, bench, refs, solveCaptured) {
  if (typeof solveCaptured !== "function") throw Error("Camera solver unavailable.");
  const { captureScreen } = require('./calculator.cjs');
  const { actionFor } = require('./ai84-link.cjs');
  const { tifiles } = require('ticalc-usb');
  const normal = await fs.readFile(path.join(bench, 'ai84-refs', 'marker.bmp'));
  const startDeadline = performance.now() + 25_000;
  function startupRemaining() {
    const ms = Math.floor(startDeadline - performance.now());
    if (ms <= 0) throw Error('Camera took too long to open.');
    return ms;
  }
  async function ensureRequest() {
    const screen = await captureScreen(calc);
    if (!normalScreen(screen, normal) || actionFor(screen, refs) !== 'take-photo')
      throw Error('Camera screen changed. Reopen Take Picture.');
    startupRemaining();
  }
  await ensureRequest();
  const pending = await pendingPicturePath(calc);
  const names = await directory(calc);
  // Only recover on an explicit, idle camera handoff. Busy/error replies leave
  // the claim intact and stop this attempt before consuming another slot.
  try { await reclaimPendingPicture(calc, pending, names); }
  catch (error) {
    console.warn('AI84 deferred previous picture cleanup:', error.message);
    throw Error('Previous camera frame is still busy. Reopen Take Picture.');
  }
  const slot = Array.from({length:10}, (_,i)=>i).find(i=>!names.has('PIC'+i));
  if (slot === undefined) throw Error('Camera preview needs one unused Pic slot.');
  const viewer = 'AICAMV8' + slot;
  const temp = await fs.mkdtemp(path.join(os.tmpdir(), 'ai84-view-'));
  const jpeg = path.join(temp, 'last-photo.jpg'), pic = path.join(temp, 'frame.8ci');
  const program = path.join(temp, viewer + '.8xp');
  let canCleanAtHandoff = false;
  try {
    await dispatch('take-photo', '', {directory:temp, bench, timeoutMs:startupRemaining()});
    const localPython = path.resolve(bench, '../../.venv/bin/python');
    const python = process.env.AI84_PYTHON || (existsSync(localPython) ? localPython : 'uv');
    const args = python === 'uv' ? ['run','--offline','--no-project','--with','pillow','--with','tivars','python'] : [];
    args.push(path.join(bench, 'stock_preview.py'), String(slot), jpeg, pic, '--viewer', program);
    await run(python, args, {timeout:startupRemaining()});
    const picture = tifiles.parseFile(new Uint8Array(await fs.readFile(pic)));
    const entry = picture.entries[0];
    if (!tifiles.isValid(picture) || picture.entries.length !== 1 || entry.type !== 7 ||
        !entry.attributes.archived || !calc.canReceive(picture)) throw Error('Invalid preview picture.');
    const file = tifiles.parseFile(new Uint8Array(await fs.readFile(program)));
    if (!tifiles.isValid(file) || file.entries.length !== 1 || file.entries[0].name !== viewer ||
        file.entries[0].type !== 5 || !calc.canReceive(file)) throw Error('Invalid camera viewer.');
    await ensureRequest();
    if (names.has(viewer)) {
      const installed = await readVariable(calc, viewer, 5);
      if (!installed.equals(Buffer.from(file.entries[0].data))) throw Error('The camera viewer name is already in use.');
    } else {
      await calc.sendFile(file);
    }
    // Check again after camera I/O: a picture created since allocation belongs to the user.
    if ((await directory(calc)).has('PIC' + slot)) throw Error('Picture slot is now in use. Reopen Take Picture.');
    await rememberPicture(pending, pictureClaim(slot, entry.data));
    await sendPicture(calc, entry, slot);
    await ensureRequest();
    const keys = [0x8e, 0xc6, 0xda, ...Array.from(viewer, c => /\d/.test(c) ? 0x8e + Number(c) : 0x9a + c.charCodeAt(0) - 65), 5];
    for (const key of keys) { await calc.pressKey(key); await delay(70); }

    // The foreground calculator program owns the ten-second deadline and the
    // keypad. The host only observes its outcome and stores an explicit capture.
    // Leave slack for the OS clock tick, a slow screenshot, and the save marker.
    const observeUntil = performance.now() + PREVIEW_TIMEOUT_MS + 6500;
    let seen = false, departedAt;
    while (performance.now() < observeUntil) {
      await delay(90);
      let bmp;
      try { bmp = await captureScreen(calc); }
      catch { continue; } // The OS may decline a screenshot while changing screens.
      if (!normalScreen(bmp, normal)) continue;
      const action = actionFor(bmp, refs);
      if (action === 'preview-save') {
        canCleanAtHandoff = true;
        await savePhoto(jpeg);
        // Send the exact original frame from this session, not a mutable latest-photo path.
        // Only the explicit shutter handoff reaches this branch.
        return await solveCaptured(temp);
      }
      // CLEAR can return to the menu between two host samples. This is the
      // invariant title strip from a physical capture of the stock AI84 menu.
      const menuHeader = bmp.subarray(54 + 960 * 30, 54 + 960 * 55);
      if (crypto.createHash('sha256').update(menuHeader).digest('hex') ===
          '8a2e89be36e87ab6e458695bc4761496e88f816c782ef23767fb62fac06aa06d') return null;
      if (isViewfinder(bmp)) {
        seen = true;
        departedAt = undefined;
      } else if (seen) {
        if (action) return null;  // A new menu choice belongs to the next request.
        departedAt ??= performance.now();
        // A save handoff takes several BASIC Output instructions to draw.
        if (performance.now() - departedAt >= 1200) return null;
      }
    }
    if (seen && departedAt !== undefined) return null;
    throw Error(seen ? 'Camera viewer did not finish. Press CLEAR.' : 'Camera viewer did not open.');
  } finally {
    // CLEAR and timeout enter AI84 locally. Sending variable commands while
    // that program is running can stall USB, so recover at the next idle open.
    if (canCleanAtHandoff) {
      try {
        const screen = await captureScreen(calc);
        if (normalScreen(screen, normal) && actionFor(screen, refs) === 'preview-save')
          await reclaimPendingPicture(calc, pending, await directory(calc));
      } catch (error) { console.warn('AI84 deferred camera picture cleanup:', error.message); }
    }
    await fs.rm(temp, {recursive:true, force:true});
  }
}
module.exports = { preview, isViewfinder, normalScreen, directory, sendPicture, removeSessionPicture, pictureClaim, rememberPicture, reclaimPendingPicture };
