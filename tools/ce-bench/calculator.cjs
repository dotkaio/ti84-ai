const { WebUSB } = require('usb');
const { writeFileSync } = require('node:fs');
const { setTimeout: delay } = require('node:timers/promises');
const usb = new WebUSB({ allowAllDevices: true });
const device = usb.getDevices().then(devices => devices.find(d =>
  d.vendorId === 0x0451 && d.productId === 0xe008 && d.productName === 'TI-84 Plus CE'
));
const calculatorOnly = new Proxy(usb, { get(target, property) {
  // Each USB worker owns one enumerated TI. A camera reconnect must not
  // trigger ticalc-usb's browser hotplug handler during a calculator request.
  if (property === 'addEventListener' || property === 'removeEventListener') return () => {};
  if (property === 'getDevices') return async () => [await device].filter(Boolean);
  const value = target[property];
  return typeof value === 'function' ? value.bind(target) : value;
}});
Object.defineProperty(globalThis.navigator, 'usb', { value: calculatorOnly });
const { ticalc } = require('ticalc-usb');

async function withCalculator(callback) {
  const usbDevice = await device;
  if (!usbDevice) throw new Error('No TI-84 Plus CE connected to this Mac');
  let calculator;
  ticalc.addEventListener('connect', value => { calculator = value; });
  try {
    await ticalc.init({supportLevel: 'beta'});
    if (!calculator || !(await calculator.isReady())) throw new Error('TI-84 USB link is unready');
    return await callback(calculator);
  } finally {
    if (usbDevice.opened) await usbDevice.close();
  }
}

async function captureScreen(calculator) {
  const protocol = calculator._d;
  await protocol.send({ type: 7, data: [0, 1, 0, 0x22] });
  const packets = [];
  let total = 0;
  for (;;) {
    const raw = Buffer.from(await protocol._receive());
    const type = raw[4];
    const size = raw.readUInt32BE(0);
    const data = [raw.subarray(5, 5 + size)];
    let received = data[0].length;
    while (received < size) {
      const remainder = Buffer.from(await protocol._receive());
      received += remainder.length;
      data.push(remainder);
    }
    if ((type !== 3 && type !== 4) || size !== received) {
      throw new Error('Invalid screenshot packet');
    }
    const payload = Buffer.concat(data, size);
    await protocol._sendAck();
    if (!packets.length && payload.readUInt16BE(4) === 0xbb00) {
      await delay(payload.readUInt32BE(6) / 1000);
      continue;
    }
    total += size;
    if (total > 153613) throw new Error('Screenshot exceeded the expected dimensions');
    packets.push(payload);
    if (type === 4) break;
  }
  const packet = Buffer.concat(packets);
  if (packet.length !== 153613 || packet.readUInt16BE(4) !== 8 ||
      packet.readUInt16BE(6) !== 1 || packet.readUInt16BE(8) !== 0x22 || packet[10] !== 0) {
    throw new Error('Unexpected calculator screenshot response');
  }
  const bmp = Buffer.alloc(54 + 320 * 240 * 3);
  bmp.write('BM');
  bmp.writeUInt32LE(bmp.length, 2);
  bmp.writeUInt32LE(54, 10);
  bmp.writeUInt32LE(40, 14);
  bmp.writeInt32LE(320, 18);
  bmp.writeInt32LE(-240, 22);
  bmp.writeUInt16LE(1, 26);
  bmp.writeUInt16LE(24, 28);
  for (let i = 0; i < 320 * 240; i++) {
    const p = packet.readUInt16LE(13 + 2 * i);
    bmp[54 + 3 * i] = Math.round((p & 31) * 255 / 31);
    bmp[55 + 3 * i] = Math.round(((p >> 5) & 63) * 255 / 63);
    bmp[56 + 3 * i] = Math.round(((p >> 11) & 31) * 255 / 31);
  }
  return bmp;
}

async function display(calculator, text) {
  for (const letter of text) {
    const key = letter === '"' ? 0xcb : letter === ' ' ? 0x99 :
      0x9a + letter.charCodeAt(0) - 65;
    await calculator.pressKey(key);
    await delay(65);
  }
}

module.exports = { withCalculator, captureScreen, display };
if (require.main === module) {
  const timeout = setTimeout(() => { console.error('Calculator timed out'); process.exit(2); }, 22000);
  withCalculator(async calculator => {
    writeFileSync(process.argv[2], await captureScreen(calculator));
    console.log('Captured 320 by 240 calculator display');
  }).then(() => { clearTimeout(timeout); process.exit(0); })
    .catch(error => { console.error(error); process.exit(1); });
}
