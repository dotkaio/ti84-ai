'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const { bodyPixels, homeOptions, watch } = require('./ai84-shortcut.cjs');
const ref = name => fs.readFileSync(path.join(__dirname, 'ai84-refs', name + '.bmp'));

function withRefs(fn) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'ai84-home-test-'));
  try {
    fs.writeFileSync(path.join(dir, 'home-5246.bmp'), ref('marker'));
    fs.writeFileSync(path.join(dir, 'home-ai84.bmp'), ref('selected'));
    return fn(dir);
  } finally { fs.rmSync(dir, { recursive: true, force: true }); }
}

test('home launch types prgmAI84 and keeps request recognition independent of the home trigger', () => {
  withRefs(dir => {
    const options = homeOptions(dir);
    assert.deepEqual(options.keys, [0xda, 0x9a, 0xa2, 0x96, 0x92]);
    assert.equal(options.identify(ref('request')), 'setup');
    fs.copyFileSync(options.markerFile, options.selectionFile);
    assert.throws(() => homeOptions(dir), /distinct normal-mode/);
  });
});

test('startup marker, cursor blink and a reconnect to an old marker cannot launch a program', async () => {
  const marker = ref('marker'), other = ref('selected');
  const cursor = Buffer.from(marker);
  bodyPixels(cursor)[195 * 320 * 3] ^= 255;
  const frames = [marker, cursor, marker, other, Error('disconnect'), marker, marker,
    other, marker, marker];
  let count = 0;
  await watch({home: true, marker: bodyPixels(marker), once: true}, async job => {
    if (job.kind === 'launch') { assert.equal(count, frames.length); return true; }
    const frame = frames[count++];
    assert.ok(frame, 'expected a launch');
    if (frame instanceof Error) throw frame;
    return frame;
  }, async () => {});
});

test('a single matching frame followed by an unrelated screen does not launch', async () => {
  const marker = ref('marker'), other = ref('selected');
  const frames = [other, marker, other, marker, marker];
  let count = 0;
  await watch({home: true, marker: bodyPixels(marker), once: true}, async job => {
    if (job.kind === 'launch') { assert.equal(count, frames.length); return true; }
    assert.ok(count < frames.length);
    return frames[count++];
  }, async () => {});
});

test('only a cleared entry or typed shortcut prefix arms the built-in template', async () => {
  const options = homeOptions();
  const marker = ref('marker');
  options.marker.copy(marker, 54 + 30 * 320 * 3);
  const other = ref('selected'), prefix = Buffer.from(marker);
  options.homeEntries[5].copy(prefix, 54 + 30 * 320 * 3);
  const alt = Buffer.from(marker);
  options.markerPhases[1].copy(alt, 54 + 30 * 320 * 3);
  const frames = [marker, other, marker, alt, prefix, other, marker, alt, prefix, marker, alt];
  let count = 0;
  await watch({...options, once:true}, async job => {
    if (job.kind === 'launch') {
      assert.equal(count, frames.length);
      assert.equal(job.home, true);
      return true;
    }
    assert.ok(count < frames.length);
    return frames[count++];
  }, async () => {});
});

test('a new camera request is serviced immediately after a completed viewer', async () => {
  const opening = ref('camera-opening');
  assert.equal(homeOptions().identify(opening), 'take-photo');
  const unrelated = Buffer.from(opening);
  unrelated.fill(255, 54 + 70 * 960, 54 + 90 * 960);
  assert.equal(homeOptions().identify(unrelated), undefined);
  let serviced = 0;
  const finished = new Error('finished');
  await assert.rejects(watch({menuOnly:true, identify:homeOptions().identify}, async job => {
    if (job.kind === 'capture') return opening;
    assert.equal(job.kind, 'service');
    serviced++;
    return 'camera-finished';
  }, async () => { if (serviced === 2) throw finished; }), finished);
  assert.equal(serviced, 2);
});
