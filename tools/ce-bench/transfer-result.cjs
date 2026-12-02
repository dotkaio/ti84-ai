const { readFileSync } = require('node:fs');
const { tifiles } = require('ticalc-usb');
const { withCalculator } = require('./calculator.cjs');

async function main() {
  const path = process.argv[2];
  if (!path || !path.toLowerCase().endsWith('.8xp')) throw new Error('Usage: node transfer-result.cjs RESULT.8xp');
  const file = tifiles.parseFile(new Uint8Array(readFileSync(path)));
  if (file.entries.length !== 1 || file.entries[0].type !== 5 ||
      !/^[A-Z][A-Z0-9]{0,7}$/.test(file.entries[0].name)) {
    throw new Error('Expected one named TI-BASIC program');
  }
  await withCalculator(async calculator => {
    if (!calculator.canReceive(file)) throw new Error('Calculator cannot receive this program');
    await calculator.sendFile(file);
  });
  console.log('Transferred ' + file.entries[0].name + '. Select it in PRGM > TI-Basic > EXEC.');
}

const timer = setTimeout(() => { console.error('Calculator timed out'); process.exit(2); }, 15000);
main().then(() => { clearTimeout(timer); process.exit(0); })
  .catch(error => { clearTimeout(timer); console.error(error.message); process.exit(1); });
