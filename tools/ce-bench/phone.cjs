const http = require('node:http');
const { randomBytes } = require('node:crypto');
const { withCalculator, display, captureScreen } = require('./calculator.cjs');
const { writeFileSync } = require('node:fs');
const { join } = require('node:path');
const { appendHistory } = require('./ai84-history.cjs');
const QRCode = require('qrcode');

const model = 'deepseek/deepseek-v4.1-flash-1017';
const gatewayKey = process.env.AI_GATEWAY_API_KEY;
if (!gatewayKey) throw new Error('Missing AI Gateway key');
const host = process.argv[2];
const token = randomBytes(16).toString('hex');
const page = `<!doctype html><html lang="en"><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>TI-84 phone test</title><style>
body{font:17px system-ui;margin:auto;padding:24px;max-width:420px;background:#f4f7f8;color:#14212a}
textarea,button{font:inherit;box-sizing:border-box;width:100%;padding:12px;border-radius:8px}
textarea{border:1px solid #687980}button{margin-top:10px;background:#164855;color:white;border:0}
output{display:block;white-space:pre-wrap;padding-top:20px;word-wrap:break-word}
</style><h1>Send to the TI-84</h1><form><label for="prompt">Ask a short question</label>
<textarea id="prompt" rows="3" maxlength="280" required>Why is the sky blue?</textarea>
<button>Stream to calculator</button></form><output aria-live="polite"></output>
<script>
const form=document.querySelector('form'), output=document.querySelector('output');
const button=form.querySelector('button'), prompt=document.querySelector('#prompt');
form.addEventListener('submit',async event=>{
  event.preventDefault(); button.disabled=true; output.textContent='Connecting…';
  try{
    const reply=await fetch('/ask',{method:'POST',headers:{Authorization:'Bearer '+location.hash.slice(1)},body:prompt.value});
    if(!reply.ok)throw new Error(await reply.text());
    const reader=reply.body.getReader(), decoder=new TextDecoder();
    output.textContent='';
    for(;;){const item=await reader.read(); if(item.done)break; output.textContent+=decoder.decode(item.value,{stream:true});}
  }catch(error){output.textContent=error.message;button.disabled=false;}
});
</script></html>`;

async function* responseText(response) {
  const decoder = new TextDecoder();
  let pending = '';
  let completed = false;
  for await (const bytes of response.body) {
    pending += decoder.decode(bytes, {stream: true});
    let end;
    while ((end = pending.indexOf('\n\n')) !== -1) {
      const lines = pending.slice(0, end).split('\n');
      pending = pending.slice(end + 2);
      const data = lines.filter(line => line.startsWith('data:')).map(line => line.slice(5).trim()).join('\n');
      if (!data || data === '[DONE]') continue;
      const event = JSON.parse(data);
      if (event.type === 'response.output_text.delta' && typeof event.delta === 'string') yield event.delta;
      if (event.type === 'response.completed') completed = true;
      if (event.type === 'error' || event.type === 'response.failed') throw new Error('Gateway stream failed');
    }
  }
  if (!completed) throw new Error('Gateway stream ended early');
}

async function run(prompt, response) {
  await withCalculator(async calculator => {
    const gateway = await fetch('https://ai-gateway.vercel.sh/v1/responses', {
      method: 'POST',
      headers: {Authorization: 'Bearer ' + gatewayKey, 'Content-Type': 'application/json'},
      body: JSON.stringify({
        model, input: prompt, stream: true, max_output_tokens: 512,
        instructions: 'Answer in one short sentence of at most 65 characters. Use only English letters and spaces, no punctuation. Write it for a small calculator screen.'
      }),
      signal: AbortSignal.timeout(42000)
    });
    if (!gateway.ok) throw new Error('Vercel AI Gateway returned HTTP ' + gateway.status);
    response.writeHead(200, {'Content-Type': 'text/plain; charset=utf-8', 'Cache-Control': 'no-store'});
    let text = '';
    for await (const delta of responseText(gateway)) {
      const clean = delta.toUpperCase().replace(/[^A-Z\s]/g, '').replace(/\s+/g, ' ');
      const chunk = (text.endsWith(' ') || !text ? clean.trimStart() : clean).slice(0, 75 - text.length);
      if (!chunk) continue;
      if (!text) {
        await calculator.pressKey(9);
        await display(calculator, '"');
      }
      await display(calculator, chunk);
      text += chunk;
      response.write(chunk);
    }
    if (!text) throw new Error('The Gateway returned no displayable text');
    await display(calculator, '"');
    await calculator.pressKey(5);
    writeFileSync(join(__dirname, 'phone-screen.bmp'), await captureScreen(calculator));
    console.log('Phone stream delivered and display captured, length ' + text.length);
    try {
      await appendHistory(prompt, text);
    } catch (error) {
      console.warn('The calculator received the answer, but saving AI84 history failed:', error.message);
      response.end('\n\nShown on the TI-84. History could not be saved.');
      return;
    }
    response.end('\n\nShown on the TI-84.');
  });
}

let used = false;
let busy = false;
const server = http.createServer(async (request, response) => {
  response.setHeader('Cache-Control', 'no-store');
  if (request.url === '/' && request.method === 'GET') {
    response.writeHead(200, {'Content-Type': 'text/html; charset=utf-8'});
    response.end(page);
    return;
  }
  if (request.url !== '/ask' || request.method !== 'POST') return response.writeHead(404).end();
  if (request.headers.authorization !== 'Bearer ' + token) return response.writeHead(403).end('Invalid test link');
  if (used || busy) return response.writeHead(409).end('This one-shot test is already in use.');
  busy = true;
  try {
    let prompt = '';
    for await (const chunk of request) {
      prompt += chunk.toString();
      if (prompt.length > 280) return response.writeHead(413).end('Prompt too long');
    }
    if (!prompt.trim()) return response.writeHead(400).end('Enter a prompt first');
    await run(prompt, response);
    used = true;
  } catch (error) {
    console.error('Phone test: ' + error.message);
    if (!response.headersSent) response.writeHead(502, {'Content-Type': 'text/plain; charset=utf-8'});
    response.end('\n' + error.message);
  } finally {
    busy = false;
  }
});

server.listen(0, host, async () => {
  const url = 'http://' + host + ':' + server.address().port + '/#' + token;
  await QRCode.toFile(process.argv[3], url, {width: 340, margin: 3});
  console.log('Phone test ready at ' + url);
  setTimeout(() => server.close(() => process.exit(0)), 600000);
});
