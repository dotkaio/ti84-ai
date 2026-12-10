'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {createLinkHandler} = require('./ai84-link.cjs');
const ref = n => fs.readFileSync(path.join(__dirname,'ai84-refs',n+'.bmp'));
function shutter() {
  const frame = ref('request');
  for (let y=150; y<170; y++) {
    const row=54+y*320*3, src=row+4*12*3;
    const bytes=Buffer.from(frame.subarray(src,src+36));
    frame.fill(255,src,src+36);
    frame.set(bytes,row+8*12*3);
  }
  return frame;
}
test('confirmed capture sends the exact session photo once and opens AI answer',async () => {
  const calls=[], keys=[];
  const handler = createLinkHandler(__dirname,{
    preview:async (c,b,r,solve) => solve('/private/session-frame'),
    dispatch:async (action,prompt,opts) => {
      calls.push(['dispatch',action,prompt,opts.directory]); return 'ANSWER: 42';
    },
    appendHistory:async (q,a) => calls.push(['history',q,a]),
    publish:async (c,b,a,h,guard) => { await guard(); calls.push(['publish',a,h]); },
    captureScreen:async () => shutter()
  });
  assert.equal(await handler({pressKey:async k=>keys.push(k)},ref('camera-opening')),'camera-finished');
  assert.deepEqual(calls,[['dispatch','ask-photo','','/private/session-frame'],['history','Solve my saved photo','ANSWER: 42'],['publish','ANSWER: 42',true]]);
  assert.equal(keys.at(-1),5);
});
test('cancel or timeout neither sends a photo nor publishes a reply', async () => {
  const forbidden = async () => { throw Error('Unexpected side effect'); };
  const handler=createLinkHandler(__dirname,{preview:async()=>null,dispatch:forbidden,publish:forbidden,appendHistory:forbidden,captureScreen:forbidden});
  assert.equal(await handler({pressKey:forbidden},ref('camera-opening')),'camera-finished');
});
test('leaving shutter screen does not launch a response over a new request', async () => {
  const forbidden=async()=>{throw Error('Unexpected side effect');};
  const handler=createLinkHandler(__dirname,{preview:async (c,b,r,solve)=>solve('/private/session'),dispatch:async()=> 'ANSWER: 42',appendHistory:async()=>{},publish:forbidden,captureScreen:async()=>ref('camera-opening')});
  assert.equal(await handler({pressKey:forbidden},ref('camera-opening')),'camera-finished');
});
