'use strict';
const fs = require('node:fs');
const fsp = require('node:fs/promises');
const os = require('node:os');
const path = require('node:path');
const { execFile } = require('node:child_process');
const delay = require('node:timers/promises').setTimeout;
const { promisify } = require('node:util');
const { readString } = require('./ai84-read-string.cjs');
const { readHistory, appendHistory } = require('./ai84-history.cjs');
const { dispatch } = require('./ai84-dispatch.cjs');
const run = promisify(execFile);

const WIDTH = 320, ROW_HEIGHT = 20, COL_WIDTH = 12, FIRST_ROW = 30;
const ACTIONS = {1:'ask', 3:'take-photo', 4:'ask-photo', 5:'setup', 6:'forget', 7:'status', 8:'preview-next', 9:'preview-save', 10:'preview-cancel', 11:'preview-next-alt'};
function validate(bmp) {
  if (bmp.length !== 54+320*240*3 || bmp.toString('ascii',0,2) !== 'BM' ||
      bmp.readUInt32LE(10)!==54 || bmp.readInt32LE(18)!==320 || bmp.readInt32LE(22)!==-240 ||
      bmp.readUInt16LE(28)!==24) throw Error('Expected an original 320 by 240 TI USB capture.');
}

// Quantize to ink/paper; keep absolute columns within the row. Normalize the
// baseline only, since home-entry and BASIC Output can differ vertically.
function inkRow(bmp, row) {
  const out = Buffer.alloc(ROW_HEIGHT*WIDTH);
  let ymin = ROW_HEIGHT, ymax = -1;
  for (let y=0; y<ROW_HEIGHT; ++y) for (let x=0; x<WIDTH; ++x) {
    const idx = 54 + ((FIRST_ROW + ROW_HEIGHT*(row-1) + y)*WIDTH+x)*3;
    if (bmp[idx]+bmp[idx+1]+bmp[idx+2] < 200) {
      out[y*WIDTH+x] = 1; ymin = Math.min(ymin,y); ymax = Math.max(ymax,y);
    }
  }
  return out.subarray(ymin*WIDTH,(ymax+1)*WIDTH);
}
function templates(marker, request) {
  validate(marker);
  const text = inkRow(marker,1), height = text.length/WIDTH;
  if (height < 4 || height > 19) throw Error('Invalid 84.84 reference font.');
  const triple = Buffer.alloc(text.length), digits = {};
  for (const col of Object.keys(ACTIONS)) digits[col] = Buffer.alloc(text.length);
  for (let y=0; y<height; ++y) {
    const row = text.subarray(y*WIDTH,(y+1)*WIDTH);
    if (row.subarray(5*COL_WIDTH).includes(1)) throw Error('Reference row must contain only 84.84.');
    for (let n=0; n<3; ++n) row.copy(triple,y*WIDTH+5*COL_WIDTH*n,0,5*COL_WIDTH);
    for (const col of Object.keys(ACTIONS)) row.copy(digits[col],y*WIDTH+(col-1)*COL_WIDTH,0,COL_WIDTH);
  }
  if (request) {
    validate(request);
    const markerRow = inkRow(request,6), digitRow = inkRow(request,7);
    const requestHeight = markerRow.length / WIDTH;
    const wifiColumn = 5; // Calibrated from the verified physical WiFi setup request.
    if (requestHeight < height || requestHeight > height + 2 ||
        !markerRow.subarray(0,triple.length).equals(triple) ||
        !digitRow.subarray(0,digits[wifiColumn].length).equals(digits[wifiColumn]) ||
        digitRow.length !== markerRow.length) throw Error('Invalid physical request reference.');
    for (const col of Object.keys(ACTIONS)) {
      digits[col] = Buffer.alloc(digitRow.length);
      for (let y=0;y<requestHeight;++y) digitRow.copy(digits[col], y*WIDTH+(col-1)*COL_WIDTH,
        y*WIDTH+(wifiColumn-1)*COL_WIDTH, y*WIDTH+wifiColumn*COL_WIDTH);
    }
    return { triple:markerRow,digits,title:inkRow(request,1) };
  }
  return { triple,digits };
}
// These two text rows identify the stock camera opening screen on the physical CE.
const cameraOpening = fs.readFileSync(path.join(__dirname,'ai84-refs','camera-opening.bmp'));
validate(cameraOpening);
const cameraTitle = inkRow(cameraOpening,1);
const cameraStatus = inkRow(cameraOpening,3);
function actionFor(bmp, refs) {
  validate(bmp);
  if (inkRow(bmp,1).equals(cameraTitle) && inkRow(bmp,3).equals(cameraStatus)) return 'take-photo';
  if (!inkRow(bmp,6).equals(refs.triple)) return;
  if (refs.title && !inkRow(bmp,1).equals(refs.title)) return;
  const row = inkRow(bmp,7);
  for (const [col,glyph] of Object.entries(refs.digits)) if (row.equals(glyph)) return ACTIONS[col];
}
const venvPython = path.resolve(__dirname, '../../.venv/bin/python');
const python = process.env.AI84_PYTHON || (fs.existsSync(venvPython) ? venvPython : 'uv');
const uvArgs = python === 'uv' ? ['run','--offline','--no-project','--with','tivars','python'] : [];
async function decode(tokens) {
  const script = 'from tivars import TIString; import sys; print(TIString(data=bytes.fromhex(sys.argv[1])).string()[1:-1],end="")';
  const { stdout } = await run(python,[...uvArgs,'-c',script,tokens.toString('hex')],{timeout:15000});
  return stdout;
}
async function sendProgram(calc, file, expectedName, benchDir) {
  const {tifiles} = require(require.resolve('ticalc-usb',{paths:[benchDir]}));
  const parsed=tifiles.parseFile(new Uint8Array(await fsp.readFile(file)));
  if (!tifiles.isValid(parsed) || parsed.entries.length !== 1 || parsed.entries[0].type !== 5 ||
      parsed.entries[0].name !== expectedName || !calc.canReceive(parsed)) throw Error('Invalid AI84 program transfer.');
  await calc.sendFile(parsed);
}
async function publish(calc, benchDir, text, updateMenu, ensureNormal) {
  const dir = await fsp.mkdtemp(path.join(os.tmpdir(),'ai84-response-'));
  try {
    const reply = path.join(dir,'response.txt'), history = path.join(dir,'history.json'), out = path.join(dir,'out');
    await fsp.writeFile(reply,text,{mode:0o600});
    let entries = updateMenu ? await readHistory() : [];
    for (;;) {
      await fsp.writeFile(history,JSON.stringify(entries),{mode:0o600});
      try {
        await run(python,[...uvArgs,path.join(benchDir,'build_ai84.py'),'--linked','--out',out,
                        '--history',history,'--response',reply],{cwd:benchDir,timeout:30000});
        break;
      } catch (e) {
        if (!entries.length || !/60000-byte build limit|more screens than the calculator supports/.test(e.stderr || '')) throw e;
        entries = entries.slice(1); // Only limit the calculator snapshot; the Mac keeps history.
      }
    }
    // The foreground bench session owns these two names on the provisioned calculator.
    // Other installed calculator programs are never transferred here.
    await ensureNormal();
    await sendProgram(calc,path.join(out,'AIMSG.8xp'),'AIMSG',benchDir);
    if (updateMenu) await sendProgram(calc,path.join(out,'AI84.8xp'),'AI84',benchDir);
    console.log('AI84 response ready. On TI: PRGM > TI-Basic > EXEC > AIMSG > ENTER.');
  } finally { await fsp.rm(dir,{recursive:true,force:true}); }
}
function createLinkHandler(benchDir, overrides = {}) {
  const dispatchAction = overrides.dispatch || dispatch;
  const storeHistory = overrides.appendHistory || appendHistory;
  const publishResult = overrides.publish || publish;
  const capture = overrides.captureScreen || (calc => require('./calculator.cjs').captureScreen(calc));
  const refsDir = path.join(benchDir,'ai84-refs');
  const headerFile = path.join(refsDir,'request.bmp');
  const request = fs.existsSync(headerFile) ? fs.readFileSync(headerFile) : undefined;
  const refs = templates(fs.readFileSync(path.join(refsDir,'marker.bmp')), request);
  if (request && actionFor(request,refs)!=='setup') throw Error('Request reference lacks the AI84 handoff signature.');
  const marker = fs.readFileSync(path.join(refsDir,'marker.bmp'));
  const { normalScreen } = require('./stock-preview.cjs');
  return async function handle(calc,bmp) {
    const ensureNormal = async () => {
      if (!normalScreen(await capture(calc),marker))
        throw Error('Normal calculator status could not be verified.');
    };
    if (!normalScreen(bmp,marker)) return false;
    const action = actionFor(bmp,refs);
    if (!action) return false;
    // The viewer handles its continuation markers inside one USB session.
    if (action.startsWith('preview-')) return false;
    let prompt = '', message, updated = false, captureAccepted = false;
    try {
      if (action==='ask') prompt = await decode(await readString(calc));
      message = action === 'take-photo'
        ? await (overrides.preview || require('./stock-preview.cjs').preview)(calc, benchDir, refs,
            directory => {
              captureAccepted = true;
              return dispatchAction('ask-photo', '', {bench:benchDir, directory});
            })
        : await dispatchAction(action,prompt,{bench:benchDir});
      // CLEAR and timeout return to AI84 on the calculator itself.
      if (action === 'take-photo' && message === null) return 'camera-finished';
      if (!message) throw Error('The accessory returned an empty response.');
      if (action==='ask' || (['ask-photo','take-photo'].includes(action) &&
          !/^(Take a photo first|Set the bench Gateway key|Saved photo supports)/.test(message))) {
        try {
          await storeHistory(action==='ask' ? prompt : 'Solve my saved photo',message);
          updated = true;
        } catch (error) {
          // Do not lose a successful AI answer merely because local history is unavailable.
          console.warn('AI84 could not update chat history.');
        }
      }
    } catch (error) {
      // Keep the physical display readable and avoid copying command-line context.
      const first = String(error.message || error).split('\n')[0];
      console.warn('AI84 action failed:', action, /^TI variable read failed, status 0x[0-9a-f]+$/.test(first) ? first : 'see AIMSG');
      message = first.startsWith('Command failed:') ? 'Bench command failed. Check the Mac connection and retry.' : first;
    }
    if (action === 'take-photo') {
      // The user may leave the idle handoff while the AI is working.
      const cameraHandoff = async () => {
        const current = await capture(calc);
        const handoff = normalScreen(current,marker) && actionFor(current,refs);
        return handoff === (captureAccepted ? 'preview-save' : 'take-photo');
      };
      if (!await cameraHandoff()) return 'camera-finished';
      await publishResult(calc,benchDir,message,updated,async () => {
        if (!await cameraHandoff()) throw Error('Camera response screen changed.');
      });
      if (await cameraHandoff()) {
        const name = 'AIMSG';
        const keys = [0x8e, 0xc6, 0xda, ...Array.from(name, ch =>
          0x9a + ch.charCodeAt(0) - 65), 5];
        for (const key of keys) { await calc.pressKey(key); await delay(70); }
      }
      return 'camera-finished';
    }
    await publishResult(calc,benchDir,message,updated,ensureNormal);
    return true;
  };
}
module.exports={createLinkHandler,templates,actionFor};
