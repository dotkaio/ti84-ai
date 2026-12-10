'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const { normalScreen, directory } = require('./stock-preview.cjs');
const { templates, actionFor } = require('./ai84-link.cjs');
const ref = name => fs.readFileSync(path.join(__dirname,'ai84-refs',name+'.bmp'));

test('camera handoffs and normal mode have independent screen checks', () => {
  const marker = ref('marker'), request = ref('request');
  assert.equal(normalScreen(request,marker), true);
  const blue = Buffer.from(request);
  blue.fill(255,54,54+120);
  assert.equal(normalScreen(blue,marker), false);
  const refs = templates(marker,request);
  for (const [col,action] of [[3,'take-photo'],[8,'preview-next'],[9,'preview-save'],
                             [10,'preview-cancel'],[11,'preview-next-alt']]) {
    // The verified request has the indicator in column 5 of row 7.
    const frame = Buffer.from(request);
    for (let y=150; y<170; y++) {
      const row=54+y*320*3, source=row+4*12*3;
      const bytes=Buffer.from(frame.subarray(source,source+36));
      frame.fill(255,source,source+36);
      frame.set(bytes,row+(col-1)*12*3);
    }
    assert.equal(actionFor(frame,refs),action);
  }
});

function packet(kind,body) {
  const data = Buffer.alloc(11+body.length);
  data.writeUInt32BE(body.length+6); data[4]=4;
  data.writeUInt32BE(body.length,5); data.writeUInt16BE(kind,9);
  body.copy(data,11); return data;
}

function header(name,type) {
  return packet(10,Buffer.concat([Buffer.from([0,name.length]),name,
    Buffer.from([0,0,1,0,2,0,0,4,0xf0,7,0,type])]));
}

test('occupied picture slots are recognized in printed and tokenized form', async () => {
  const packets=[header(Buffer.from('Pic5'),7),header(Buffer.from([0x60,9]),7),
    header(Buffer.from('AIVIEW2'),5),packet(0xdd00,Buffer.alloc(0))];
  const calc={_d:{async send(p){assert.equal(p.type,9);},async _sendAck(){},
    async _receive(){return packets.shift();}}};
  assert.deepEqual([...(await directory(calc))],['PIC5','PIC0','AIVIEW2']);
});

test('unknown picture naming prevents allocation',async () => {
  const calc={_d:{async send(){},async _sendAck(){},
    async _receive(){return header(Buffer.from([0x60,42]),7);}}};
  await assert.rejects(directory(calc),/picture slot/);
});

test('picture transfer advertises a CE picture in archive and acknowledges the calculator', async () => {
  const {sendPicture} = require('./stock-preview.cjs');
  const sent = [];
  let acks = 0;
  const calc = {_d: {async send(p) { sent.push(p); }, async _sendAck() { acks++; },
    async _receive() { return packet(0xaa00, Buffer.alloc(0)); }}};
  await sendPicture(calc, {data:Buffer.from([2,0,11,11]), attributes:{version:10}}, 0);
  assert.deepEqual(sent.map(p=>p.type), [11,13,0xdd00]);
  assert.equal(Buffer.from(sent[0].data.slice(2,6)).toString(), 'Pic0');
  assert.deepEqual(sent[0].data.slice(14,22), [0,2,0,4,0xf0,0x0f,0,7]);
  assert.deepEqual(sent[0].data.slice(22,27), [0,3,0,1,1]);
  assert.equal(acks,2);
});

test('picture cleanup verifies exact bytes and honors protection', async () => {
  const {removeSessionPicture} = require('./stock-preview.cjs');
  const frame = Buffer.from([2,0,0x12,0x34]);
  for (const matches of [false,true]) {
    const sent = [];
    const packets = [header(Buffer.from('Pic2'),7),packet(13,frame),packet(0xaa00,Buffer.alloc(0))];
    const calc = {_d:{async send(p){sent.push(p);},async _receive(){return packets.shift();},async _sendAck(){}}};
    assert.equal(await removeSessionPicture(calc,2,matches ? frame : Buffer.from([2,0,0x12,0x35])),matches);
    assert.deepEqual(sent.map(p=>p.type), matches ? [12,16] : [12]);
    if (matches) assert.deepEqual(sent[1].data,[0,4,80,105,99,50,0,0,1,0,0x11,0,4,0xf0,0x0b,0,7,0,0,0,0,0]);
  }
});

test('picture read accepts only the token for the requested slot', async () => {
  const {readVariable} = require('./ai84-read-string.cjs');
  const frame = Buffer.from([2,0,0x12,0x34]);
  for (const token of [9,0,10]) {
    const packets = [header(Buffer.from([0x60,token]),7),packet(13,frame)];
    const calc = {_d:{async send(){},async _receive(){return packets.shift();},async _sendAck(){}}};
    const result = readVariable(calc,'Pic0',7);
    if (token === 9) assert.deepEqual(await result, frame);
    else await assert.rejects(result, /different variable/);
  }
});

test('the stock viewfinder footer is recognized across the picture offsets', () => {
  const {isViewfinder} = require('./stock-preview.cjs');
  const base = ref('marker');
  assert.equal(isViewfinder(base), false);
  for (const left of [26, 27]) {
    const frame = Buffer.from(base), top = 193;
    function rect(x, y, width, height, value) {
      for (let row = y; row < y + height; ++row) {
        const start = 54 + ((top + row) * 320 + left + x) * 3;
        frame.fill(value, start, start + width * 3);
      }
    }
    rect(0, 0, 266, 18, 0);
    rect(8, 2, 39, 14, 255);
    assert.equal(isViewfinder(frame), false);
    rect(140, 2, 39, 14, 255);
    assert.equal(isViewfinder(frame), true);
  }
});

test('pending preview cleanup survives a busy calculator and a relay restart', async t => {
  const {pictureClaim, rememberPicture, reclaimPendingPicture} = require('./stock-preview.cjs');
  const tmp = await fs.promises.mkdtemp(path.join(require('node:os').tmpdir(), 'ai84-claim-'));
  t.after(() => fs.promises.rm(tmp, {recursive:true,force:true}));
  const file = path.join(tmp,'device.json'), frame = Buffer.from([2,0,0x24,0x42]);
  const claim = pictureClaim(2,frame);
  await rememberPicture(file, claim);
  await assert.rejects(rememberPicture(file,pictureClaim(7,frame)), {code:'EEXIST'});
  const sent = [], names = new Set(['PIC2', 'PIC3']);
  let queue = [packet(0xee00,Buffer.from([0,0x1b]))];
  const calc = {_d:{async send(req){sent.push(req.type);}, async _sendAck(){},
    async _receive(){if (!queue.length) throw Error('No more replies');return queue.shift();}}};
  await assert.rejects(reclaimPendingPicture(calc,file,names), /status 0x1b/);
  assert.deepEqual(JSON.parse(await fs.promises.readFile(file,'utf8')), claim);
  queue = [header(Buffer.from('Pic2'),7), packet(13,frame), packet(0xaa00,Buffer.alloc(0)),
    header(Buffer.from('Pic3'),7), packet(0xdd00,Buffer.alloc(0))];
  await reclaimPendingPicture(calc,file,names);
  assert.deepEqual([...names], ['PIC3']);
  assert.deepEqual(sent, [12,12,16,9]);
  await assert.rejects(fs.promises.stat(file), {code:'ENOENT'});
});

test('changed, already missing, and unclaimed pictures are never deleted',async t => {
  const {pictureClaim, rememberPicture, reclaimPendingPicture} = require('./stock-preview.cjs');
  const tmp = await fs.promises.mkdtemp(path.join(require('node:os').tmpdir(),'ai84-preserve-'));
  t.after(() => fs.promises.rm(tmp,{recursive:true,force:true}));
  const file = path.join(tmp,'device.json'), frame = Buffer.from([2,0,0x24,0x42]);
  const sent = [], queue = [header(Buffer.from('Pic2'),7),packet(13,Buffer.from([2,0,0x24,0x43]))];
  const calc = {_d:{async send(req){sent.push(req.type);},async _sendAck(){},async _receive(){return queue.shift();}}};
  for (const occupied of [true,false]) {
    await rememberPicture(file,pictureClaim(2,frame));
    const names = new Set(occupied ? ['PIC2','PIC4'] : ['PIC4']);
    const before = [...names];
    await reclaimPendingPicture(calc,file,names);
    assert.deepEqual([...names],before);
    await assert.rejects(fs.promises.stat(file), {code:'ENOENT'});
  }
  await reclaimPendingPicture(calc,file,new Set(['PIC2']));
  assert.deepEqual(sent,[12]);
});
