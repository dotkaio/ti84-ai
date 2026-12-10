// Read AI84's request string on a stock TI-84 Plus CE using Direct USB.
// Wire layout follows TiLP's calc_84p.cc recv_var and dusb_cmd_s_var_request.
'use strict';
const { setTimeout: wait } = require('node:timers/promises');

async function receive(protocol, expectedType) {
  const cap = 65543;
  let chunks = [], total = 0, delays = 0;
  for (;;) {
    const first = Buffer.from(await protocol._receive());
    if (first.length < 5) throw new Error('Truncated USB packet header');
    const size = first.readUInt32BE(0), packetType = first[4];
    if (![3,4].includes(packetType) || !size || size + total > cap) {
      throw new Error('Invalid USB variable packet');
    }
    let chunk = first.subarray(5), received = chunk.length;
    chunks.push(chunk);
    while (received < size) {
      chunk = Buffer.from(await protocol._receive());
      if (!chunk.length) throw new Error('Incomplete USB variable packet');
      received += chunk.length;
      chunks.push(chunk);
    }
    if (received !== size) throw new Error('Variable packet length mismatch');
    await protocol._sendAck();
    total += size;
    if (packetType === 3) continue;
    const message = Buffer.concat(chunks);
    if (message.length < 6 || message.readUInt32BE(0) !== total - 6) throw new Error('Invalid variable reply');
    const kind = message.readUInt16BE(4), body = message.subarray(6);
    if (Array.isArray(expectedType) && expectedType.includes(kind)) return { kind, body };
    if (kind === expectedType) return body;
    if (kind === 0xEE00 && body.length >= 2) throw new Error('TI variable read failed, status 0x' + body.readUInt16BE().toString(16));
    if (kind !== 0xBB00 || body.length !== 4 || ++delays > 8 || body.readUInt32BE() > 3000000) {
      throw new Error('Unexpected TI reply 0x' + kind.toString(16));
    }
    await wait(body.readUInt32BE() / 1000);
    chunks = []; total = 0;
  }
}

async function readVariable(calculator, variableName, type) {
  const protocol = calculator._d;
  const name = Buffer.from(variableName, 'ascii');
  await protocol.send({type: 0x000C, data: [
    0, name.length, ...name, 0,             // empty folder, NUL-terminated name
    1, 255, 255, 255, 255,                 // variable request flags
    0, 3, 0, 3, 0, 8, 0, 1,              // return archive flag, version and size
    0, 1, 0, 0x11, 0, 4, 0xF0, 7, 0, type, // requested TI variable type
    0, 0
  ]});
  const header = await receive(protocol, 0x000A);
  const contents = await receive(protocol, 0x000D);
  const returned = header.subarray(2, 2 + header[1]);
  // Some CE replies identify Pic1..Pic0 with the two-byte TI picture token.
  const samePicture = type === 7 && returned.length === 2 && returned[0] === 0x60 &&
    returned[1] <= 9 && variableName === 'Pic' + ((returned[1] + 1) % 10);
  if (header.length < 9 || header[0] !== 0 || header[2 + header[1]] !== 0 ||
      (!returned.equals(name) && !samePicture)) {
    throw new Error('Calculator returned a different variable');
  }
  if (contents.length < 2 || contents.readUInt16LE(0) !== contents.length - 2) {
    throw new Error('Invalid TI variable length');
  }
  return contents;
}

async function readString(calculator) {
  return (await readVariable(calculator, 'Str9', 4)).subarray(2);
}

module.exports = { readString, readVariable, receive };
