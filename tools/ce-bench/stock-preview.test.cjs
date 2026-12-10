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
    if (matches) assert.deepEqual(sent[1].data,[0,4,80,105,99,50,0,0,1,0,2,0,4,240,15,0,7,0,0,0,0,0]);
  }
});
