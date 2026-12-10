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

async function removeSessionPicture(calc, slot, expected) {
  const variable = 'Pic' + slot;
  if (!(await readVariable(calc, variable, 7)).equals(Buffer.from(expected))) return false;
  const name = Buffer.from(variable, 'ascii');
  // DUSB MODIF_VAR with CE picture type and an empty destination deletes
  // the matched picture. The byte after the source attributes honors protection.
  await calc._d.send({type:0x10, data:[
    0, name.length, ...name, 0, 0, 1, 0, 2, 0, 4, 0xf0, 0x0f, 0, 7, 0, 0, 0, 0, 0
  ]});
  await receive(calc._d, 0xaa00);
  return true;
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

async function preview(calc, bench, refs) {
  const { captureScreen } = require('./calculator.cjs');
  const { actionFor } = require('./ai84-link.cjs');
  const { tifiles } = require('ticalc-usb');
  const normal = await fs.readFile(path.join(bench,'ai84-refs','marker.bmp'));
  async function state() {
    const bmp = await captureScreen(calc);
    if (!normalScreen(bmp, normal)) throw Error('Preview requires the normal calculator screen.');
    return actionFor(bmp, refs);
  }
  async function requireState(expected) {
    if (await state() !== expected) throw Error('Camera screen changed. Reopen Take Picture.');
  }
  let deadline = performance.now() + 25_000; // bounded startup before first image
  const timeLeft = () => Math.max(0, Math.floor(deadline - performance.now()));
  await requireState('take-photo');
  const names = await directory(calc);
  const slot = Array.from({length:10}, (_,i)=>i).find(i=>!names.has('PIC'+i));
  if (slot === undefined) throw Error('Camera preview needs one unused Pic slot.');
  const viewer = 'AICAMV5'+slot;
  const temp = await fs.mkdtemp(path.join(os.tmpdir(),'ai84-view-'));
  const jpeg = path.join(temp,'last-photo.jpg'), pic = path.join(temp,'frame.8ci');
  const program = path.join(temp,viewer+'.8xp');
  let expected = 'take-photo', first = true, phase = 0, sessionEntry;
  let result = 'Camera closed after inactivity.';
  const localPython = path.resolve(bench, '../../.venv/bin/python');
  try {
    while (timeLeft() > 0) {
      await dispatch('take-photo','',{directory:temp,bench,timeoutMs:Math.max(1,timeLeft())});
      if (!timeLeft()) break;
      const python = process.env.AI84_PYTHON || (existsSync(localPython) ? localPython : 'uv');
      const args = [...(python === 'uv' ? ['run','--offline','--no-project','--with','pillow','--with','tivars','python'] : []),
        path.join(bench,'stock_preview.py'), String(slot), jpeg, pic];
      if (first) args.push('--viewer',program);
      await run(python,args,{timeout:Math.max(1,timeLeft())});
      if (!timeLeft()) break;
      await requireState(expected);
      const picture = tifiles.parseFile(new Uint8Array(await fs.readFile(pic)));
      const entry = picture.entries[0];
      if (!tifiles.isValid(picture) || picture.entries.length!==1 || entry.type!==7 ||
          !entry.attributes.archived || !calc.canReceive(picture)) throw Error('Invalid preview picture.');
      if (first) {
        const file = tifiles.parseFile(new Uint8Array(await fs.readFile(program)));
        if (!tifiles.isValid(file) || file.entries.length!==1 || file.entries[0].name!==viewer ||
            file.entries[0].type!==5 || !calc.canReceive(file)) throw Error('Invalid camera viewer.');
        if (names.has(viewer)) {
          const installed = await readVariable(calc, viewer, 5);
          if (!installed.equals(Buffer.from(file.entries[0].data)))
            throw Error('The camera viewer name is already in use.');
        } else {
          await calc.sendFile(file);
        }
      }
      if (!timeLeft()) break;
      await sendPicture(calc,entry,slot);
      sessionEntry = entry;
      await requireState(expected);
      if (!timeLeft()) break;
      // Enter the explicit program token and name on the idle handoff screen.
      // TI BASIC Stop returns to the home prompt before these keys are sent.
      const keys = [0x8e + phase, 0xc6, 0xda,...Array.from(viewer,c=>/\d/.test(c) ? 0x8e+Number(c) : 0x9a+c.charCodeAt(0)-65),5];
      for (const key of keys) { await calc.pressKey(key); await delay(70); }
      if (first) deadline = performance.now() + PREVIEW_TIMEOUT_MS;
      // A running TI-BASIC viewer exits by itself after its short frame window.
      // Wait briefly for that handoff even if the session expires mid-frame.
      let next;
      do {
        await delay(120);
        // Some OS contexts temporarily decline screenshots while drawing. Only a
        // fresh, normal-mode handoff authorizes another transfer.
        let current;
        try { current = await state(); } catch { continue; }
        if (current === 'preview-save' || current === 'preview-cancel' ||
            current === (phase ? 'preview-next-alt' : 'preview-next')) { next=current; break; }
      } while (performance.now() < deadline + 2500);
      if (!next) {
        if (!timeLeft()) break;
        throw Error('Camera viewer did not return a frame acknowledgement.');
      }
      first = false;
      if (next.startsWith('preview-next')) { expected = next; phase ^= 1; continue; }
      const captured = next === 'preview-save';
      if (captured && !timeLeft()) break;
      if (captured) await savePhoto(jpeg);
      result = captured ? 'Photo saved. Choose Ask about photo to use this frame.' : 'Camera cancelled.';
      break;
    }
  } catch (error) {
    if (timeLeft()) throw error;
  } finally {
    if (sessionEntry) {
      try {
        if (!await removeSessionPicture(calc, slot, sessionEntry.data)) {
          console.warn('AI84 left the calculator picture in place because its contents changed.');
        }
      } catch {
        console.warn('AI84 could not confirm cleanup of the calculator picture.');
      }
    }
    await fs.rm(temp,{recursive:true,force:true});
  }
  return result;
}
module.exports = { preview, normalScreen, directory, sendPicture, removeSessionPicture };
