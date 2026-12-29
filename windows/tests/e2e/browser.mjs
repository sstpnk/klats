// Chromium regression using an isolated local page/profile. Node 22+ and Chrome are required.
// Takes focus only in its own fixture window. Never uses the user's browser profile or tabs.
import { createServer } from 'node:http';
import { spawn, spawnSync } from 'node:child_process';
import { readFile, mkdir, rm } from 'node:fs/promises';
import { dirname, resolve, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const here = dirname(fileURLToPath(import.meta.url));
const build = resolve(process.argv[2] || join(here, '../../build/release'));
const profile = resolve(here, '../../build/browser-profile');
const chrome = process.env.KLATS_TEST_CHROME || 'C:/Program Files/Google/Chrome/Application/chrome.exe';
const sleep = ms => new Promise(resolve => setTimeout(resolve, ms));
const html = `<!doctype html><meta charset="utf-8"><title>Klats browser regression</title>
<style>body{font:16px sans-serif;padding:20px}textarea,[contenteditable]{display:block;width:360px;height:150px;overflow:auto;white-space:pre-wrap;border:1px solid #888;margin:12px}</style>
${'<div role="group">'.repeat(16)}
<label>Plain text<textarea id="plain" spellcheck="false"></textarea></label>
<label>Contenteditable<div id="rich" contenteditable="true" role="textbox" aria-multiline="true" spellcheck="false"></div></label>
${'</div>'.repeat(16)}
<script>
window.largestSelection = 0;
document.addEventListener('selectionchange', () => {
 const e = document.activeElement;
 const n = e?.tagName === 'TEXTAREA' ? e.selectionEnd-e.selectionStart : getSelection().toString().length;
 largestSelection = Math.max(largestSelection, n);
});
</script>`;
const server = createServer((_, response) => {
  response.writeHead(200, {'Content-Type':'text/html; charset=utf-8'});
  response.end(html);
});
await new Promise(resolve => server.listen(0, '127.0.0.1', resolve));
const url = `http://127.0.0.1:${server.address().port}/`;
await mkdir(profile, {recursive:true});
await rm(join(profile, 'DevToolsActivePort'), {force:true});
const chromeArgs = [`--user-data-dir=${profile}`, '--remote-debugging-port=0', '--no-first-run',
 '--no-default-browser-check', '--disable-background-networking', '--disable-component-update',
 '--disable-sync', '--disable-extensions', `--app=${url}`];
if (process.argv.includes('--force-accessibility')) chromeArgs.push('--force-renderer-accessibility');
const browser = spawn(chrome, chromeArgs, {stdio:'ignore', windowsHide:true});

class CDP {
  constructor(socket) {
    this.socket = socket;
    this.nextId = 0;
    this.pending = new Map();
    socket.addEventListener('message', ({data}) => {
      const message = JSON.parse(data);
      const pending = this.pending.get(message.id);
      if (!pending) return;
      this.pending.delete(message.id);
      clearTimeout(pending.timer);
      message.error ? pending.reject(Error(JSON.stringify(message.error))) : pending.resolve(message.result);
    });
    socket.addEventListener('close', () => {
      for (const pending of this.pending.values()) { clearTimeout(pending.timer); pending.reject(Error('Browser closed')); }
      this.pending.clear();
    });
  }
  static async connect(url) {
    const socket = new WebSocket(url);
    await new Promise((resolve,reject) => {socket.addEventListener('open', resolve, {once:true});socket.addEventListener('error', reject, {once:true});});
    return new CDP(socket);
  }
  call(method, params = {}) {
    const id = ++this.nextId;
    return new Promise((resolve,reject) => {
      const timer = setTimeout(() => {this.pending.delete(id);reject(Error(`Timed out: ${method}`));}, 5000);
      this.pending.set(id,{resolve,reject,timer});
      this.socket.send(JSON.stringify({id,method,params}));
    });
  }
  async evaluate(expression) {
    const response = await this.call('Runtime.evaluate',{expression,returnByValue:true,awaitPromise:true});
    if(response.exceptionDetails) throw Error(JSON.stringify(response.exceptionDetails));
    return response.result.value;
  }
}

let cdp;
let failures = 0;
try {
  let port;
  for(let i=0;i<100 && !port;i++) {
    try {port = Number((await readFile(join(profile,'DevToolsActivePort'),'utf8')).split('\n')[0]);} catch {}
    if(!port) await sleep(100);
  }
  if(!port) throw Error('Chrome did not expose its isolated debugging port');
  let page;
  for(let i=0;i<100 && !page;i++) {
    const pages = await (await fetch(`http://127.0.0.1:${port}/json/list`)).json();
    page = pages.find(page => page.url === url);
    if(!page) await sleep(100);
  }
  if(!page) throw Error('Local browser fixture not found');
  cdp = await CDP.connect(page.webSocketDebuggerUrl);
  await cdp.call('Page.bringToFront');
  for(let i=0;i<100 && !await cdp.evaluate("document.readyState==='complete' && !!document.getElementById('rich')");i++) await sleep(50);
  const longPrefix = 'предыдущее слово '.repeat(160);
  const cases = [
    // Run a real conversion before any empty-field queries can warm up accessibility.
    {name:'initial word',input:'тест ,kjr',expected:'тест блок',word:4},
    {name:'empty field',input:'',expected:'',word:0},
    {name:'whitespace field',input:'   ',expected:'   ',word:0},
    {name:'short word',input:'тест ,kjr',expected:'тест блок',word:4},
    {name:'trailing spaces',input:'тест ,kjr   ',expected:'тест блок   ',word:7},
    {name:'reverse layout',input:'тест блок   ',expected:'тест ,kjr   ',word:7},
    {name:'wrapped sentence',input:longPrefix+',kjr   ',expected:longPrefix+'блок   ',word:7},
    {name:'caret inside sentence',input:'тест ,kjr   хвост',caret:12,expected:'тест блок   хвост',word:7},
    {name:'preceding newline',input:'строка\nтест ,kjr  ',expected:'строка\nтест блок  ',word:6},
    {name:'emoji before word',input:'🙂 ,kjr ',expected:'🙂 блок ',word:5},
    {name:'empty line',input:'строка\n   ',expected:'строка\n   ',word:0},
  ];
  for(const id of ['plain','rich']) {
    for(const test of cases) {
      await cdp.evaluate(`(() => {
        const e = document.getElementById(${JSON.stringify(id)});
        const input = ${JSON.stringify(test.input)};
        if(e.tagName==='TEXTAREA') e.value=input; else e.textContent=input;
        e.focus();
        const caret=${test.caret ?? test.input.length};
        if(e.tagName==='TEXTAREA') e.setSelectionRange(caret,caret); else {
          const range=document.createRange();if(e.firstChild) range.setStart(e.firstChild,caret);else range.selectNodeContents(e);range.collapse(true);
          getSelection().removeAllRanges();getSelection().addRange(range);
        }
      })()`);
      await sleep(150);
      await cdp.evaluate('largestSelection=0');
      const key = spawnSync(join(build,'klats_smoke.exe'),['--browser-pause'],{encoding:'utf8',windowsHide:true});
      if(key.status!==0) throw Error(`Fixture focus/Pause failed (${key.status}): ${key.stdout} ${key.stderr}`);
      let actual;
      for(let i=0;i<40;i++) {
        await sleep(100);
        actual=await cdp.evaluate(`(() => {const e=document.getElementById(${JSON.stringify(id)});return e.tagName==='TEXTAREA'?e.value:e.textContent})()`);
        if(actual===test.expected) break;
      }
      await sleep(400);
      const selected=await cdp.evaluate('largestSelection');
      const ok=actual===test.expected && selected<=test.word;
      console.log(`${ok?'ok':'FAIL'} ${id}: ${test.name}; maximum selection=${selected}, limit=${test.word}`);
      if(!ok) throw Error(`${id}: ${test.name} failed`);
    }
  }
  console.log(`${failures} browser tests failed`);
} catch(error) {
  console.log(`ERROR ${error.stack}`);
  ++failures;
} finally {
  if(cdp) {await cdp.call('Browser.close').catch(()=>{});cdp.socket.close();}
  if(browser.exitCode===null) browser.kill();
  server.closeAllConnections();
  server.close();
}
process.exitCode=failures?1:0;
