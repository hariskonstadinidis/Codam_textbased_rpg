// Browser gate: drives headless Chrome over DevTools.  Node >= 22, no packages.
//
//   node tests/web/run.mjs --web build/web --solve build/eval/solve --out build/eval/web
//                          [--jobs N] [--only substring] [--new-combat]
//
// Prints one "CHECK <row> <PASS|FAIL> <name> -- detail" line per check.
// Env: CHROME (binary), CHROME_FLAGS (extra flags, e.g. --no-sandbox).
//
// The game draws to a canvas, so this needs a way to know what it is showing.
// If the page defines  window.codamState = {phase, seed, runs, day}  that is
// used; otherwise screens are recognised from the pixels of the 104x36 grid and
// the seed is assumed to be 1 (what the build hard-codes today).

import { spawn, execFileSync } from 'node:child_process';
import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';
import zlib from 'node:zlib';

const arg = (n, d) => { const i = process.argv.indexOf(n); return i > 0 ? process.argv[i + 1] : d; };
const WEB = path.resolve(arg('--web', 'build/web'));
const SOLVE = path.resolve(arg('--solve', 'build/eval/solve'));
const OUT = path.resolve(arg('--out', 'build/eval/web'));
const JOBS = Math.max(1, +arg('--jobs', 2));
const ONLY = arg('--only', '');
const COMBAT = process.argv.includes('--new-combat'); // the page is the separate version
const CHROME = process.env.CHROME || 'google-chrome';
const EXTRA = (process.env.CHROME_FLAGS || '').split(' ').filter(Boolean);
const COLS = 104, ROWS = 36;
const sleep = ms => new Promise(r => setTimeout(r, ms));

const DESKTOP = { name: 'desktop', w: 1366, h: 768, dpr: 1, mobile: false };
const PHONE = { name: 'phone', w: 390, h: 844, dpr: 2, mobile: true };

// --- static server ------------------------------------------------------------
const PAGE = fs.existsSync(path.join(WEB, 'index.html')) ? 'index.html' : 'codam.html';
const server = http.createServer((req, res) => {
  const name = decodeURIComponent(req.url.split('?')[0]).replace(/^\/+/, '') || PAGE;
  const file = path.join(WEB, name);
  if (name === 'favicon.ico') { res.writeHead(204); return res.end(); }
  if (!file.startsWith(WEB + path.sep) || !fs.existsSync(file)) { res.writeHead(404); return res.end(); }
  const type = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm',
                 '.json': 'application/json', '.png': 'image/png', '.svg': 'image/svg+xml',
                 '.css': 'text/css' }[path.extname(file)] || 'application/octet-stream';
  res.writeHead(200, { 'content-type': type });
  fs.createReadStream(file).pipe(res);
});

// --- PNG -> pixels ------------------------------------------------------------
function decodePng(buf) {
  let o = 8, w = 0, h = 0, ch = 4; const idat = [];
  while (o < buf.length) {
    const len = buf.readUInt32BE(o), type = buf.toString('ascii', o + 4, o + 8), d = buf.subarray(o + 8, o + 8 + len);
    if (type === 'IHDR') { w = d.readUInt32BE(0); h = d.readUInt32BE(4); ch = d[9] === 6 ? 4 : 3; }
    if (type === 'IDAT') idat.push(d);
    o += 12 + len;
  }
  const raw = zlib.inflateSync(Buffer.concat(idat)), stride = w * ch, px = Buffer.alloc(h * stride);
  for (let y = 0; y < h; y++) {
    const f = raw[y * (stride + 1)];
    for (let x = 0; x < stride; x++) {
      const v = raw[y * (stride + 1) + 1 + x];
      const a = x >= ch ? px[y * stride + x - ch] : 0, b = y ? px[(y - 1) * stride + x] : 0,
            c = x >= ch && y ? px[(y - 1) * stride + x - ch] : 0;
      let p = 0;
      if (f === 1) p = a; else if (f === 2) p = b; else if (f === 3) p = (a + b) >> 1;
      else if (f === 4) { const t = a + b - c, pa = Math.abs(t - a), pb = Math.abs(t - b), pc = Math.abs(t - c);
        p = pa <= pb && pa <= pc ? a : pb <= pc ? b : c; }
      px[y * stride + x] = (v + p) & 255;
    }
  }
  return { w, h, ch, px };
}

// Per grid cell: how many sampled pixels are lit, and how many are amber.
function cellsOf(img) {
  const lit = [], amber = [], cw = img.w / COLS, chh = img.h / ROWS;
  for (let cy = 0; cy < ROWS; cy++) for (let cx = 0; cx < COLS; cx++) {
    let l = 0, am = 0, n = 0;
    for (let y = Math.floor(cy * chh + 1); y < (cy + 1) * chh - 1; y++)
      for (let x = Math.floor(cx * cw + 1); x < (cx + 1) * cw - 1; x++) {
        const i = (y * img.w + x) * img.ch, r = img.px[i], g = img.px[i + 1], b = img.px[i + 2];
        n++;
        if (g > 32 || r > 60) l++;
        if (r > 120 && g > 70 && b < 110 && r > g) am++;
      }
    lit.push(n ? l / n : 0); amber.push(n ? am / n : 0);
  }
  return { lit, amber };
}
const occupied = (c, x, y) => c.lit[y * COLS + x] > 0.04;
function rowCount(c, y, x0, x1) { let n = 0; for (let x = x0; x <= x1; x++) if (occupied(c, x, y)) n++; return n; }

function classify(c) {
  let low = 0; for (let y = 28; y <= 33; y++) low += rowCount(c, y, 0, COLS - 1);
  let amber = 0; for (let y = 8; y <= 12; y++) for (let x = 22; x < 82; x++) if (c.amber[y * COLS + x] > 0.15) amber++;
  if (low <= 6) {
    if (amber > 40) return 'blackhole';
    if (rowCount(c, 34, 2, 45) > 15) return 'summary';
  }
  if (occupied(c, 26, 9) && occupied(c, 77, 9) && rowCount(c, 1, 0, COLS - 1) === 0) return 'login';
  if (low > 60 && rowCount(c, 34, 0, COLS - 1) > 60) return 'encounter';
  return 'other';
}

// --- one Chrome ---------------------------------------------------------------
let seq = 0;
class Browser {
  constructor(view, label) { this.view = view; this.label = label; this.errors = []; this.external = []; this.missing = new Set(); }
  async open() {
    const prof = this.prof = path.join(OUT, 'profile-' + process.pid + '-' + seq++);
    fs.rmSync(prof, { recursive: true, force: true });
    this.proc = spawn(CHROME, ['--headless=new', '--remote-debugging-port=0', '--user-data-dir=' + prof,
      '--no-first-run', '--no-default-browser-check', '--use-angle=swiftshader', '--enable-unsafe-swiftshader',  // the same everywhere; CHROME_FLAGS can ask for a GPU
      '--disable-background-networking', '--disable-component-update', ...EXTRA, 'about:blank'], { stdio: 'ignore' });
    let target;
    for (let i = 0; i < 100 && !target; i++) {
      await sleep(100);
      try {
        const port = fs.readFileSync(path.join(prof, 'DevToolsActivePort'), 'utf8').split('\n')[0];
        target = (await (await fetch(`http://127.0.0.1:${port}/json`)).json()).find(t => t.type === 'page');
      } catch {}
    }
    if (!target) throw new Error('Chrome did not start');
    this.ws = new WebSocket(target.webSocketDebuggerUrl);
    await new Promise((res, rej) => { this.ws.onopen = res; this.ws.onerror = rej; });
    let id = 0; const wait = new Map();
    this.cmd = (method, params = {}) => new Promise((res, rej) => {
      wait.set(++id, { res, rej, method });
      this.ws.send(JSON.stringify({ id, method, params }));
    });
    this.ws.onmessage = e => {
      const m = JSON.parse(e.data);
      if (m.id) { const w = wait.get(m.id); wait.delete(m.id); if (w) m.error ? w.rej(new Error(w.method + ': ' + m.error.message)) : w.res(m.result); return; }
      const p = m.params;
      if (m.method === 'Fetch.requestPaused') {
        // Nothing leaves the machine; external requests are recorded and stubbed.
        if (p.request.url.startsWith(this.origin)) this.cmd('Fetch.continueRequest', { requestId: p.requestId }).catch(() => {});
        else { this.external.push(p.request.url.slice(0, 120));
               this.cmd('Fetch.fulfillRequest', { requestId: p.requestId, responseCode: 200, body: '' }).catch(() => {}); }
      } else if (m.method === 'Runtime.exceptionThrown') {
        this.errors.push('exception: ' + (p.exceptionDetails.exception?.description || p.exceptionDetails.text).slice(0, 200));
      } else if (m.method === 'Runtime.consoleAPICalled' && (p.type === 'error' || p.type === 'assert')) {
        this.errors.push('console.error: ' + p.args.map(a => a.value ?? a.description).join(' ').slice(0, 200));
      } else if (m.method === 'Log.entryAdded' && p.entry.level === 'error') {
        this.errors.push('log: ' + p.entry.text.slice(0, 200) + ' ' + (p.entry.url || '').slice(0, 80));
      }
    };
    this.origin = `http://127.0.0.1:${server.address().port}/`;
    for (const d of ['Page', 'Runtime', 'Log']) await this.cmd(d + '.enable');
    await this.cmd('Fetch.enable', { patterns: [{ urlPattern: 'http://*' }, { urlPattern: 'https://*' }] });
    const v = this.view;
    await this.cmd('Emulation.setDeviceMetricsOverride', { width: v.w, height: v.h, deviceScaleFactor: v.dpr, mobile: v.mobile });
    if (v.mobile) await this.cmd('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 });
  }
  close() {
    try { this.ws.close(); } catch {}
    try { this.proc.kill(); } catch {}
    setTimeout(() => fs.rmSync(this.prof, { recursive: true, force: true, maxRetries: 3 }), 500);
  }
  async ev(expr) {
    const r = await this.cmd('Runtime.evaluate', { expression: expr, returnByValue: true, awaitPromise: true });
    return r.result?.value;
  }
  frames(n = 2) {
    return this.ev(`new Promise(r=>{let n=${n};const f=()=>--n<0?r(1):requestAnimationFrame(f);requestAnimationFrame(f);})`);
  }
  async rect(sel) {
    return this.ev(`(()=>{const e=${sel};if(!e)return null;const r=e.getBoundingClientRect();
      return {x:r.left,y:r.top,w:r.width,h:r.height,sx:scrollX,sy:scrollY}})()`);
  }
  async load(method = 'mouse') {
    await this.cmd('Page.navigate', { url: this.origin + PAGE });
    for (let i = 0; i < 100; i++) {
      await sleep(200);
      if (await this.ev(`document.readyState==='complete' && !!document.getElementById('canvas')`)) {
        await startOverlay(this, method);     // it covers the canvas
        try { if ((await this.phase()) === 'login') return; } catch {}
      }
    }
    await this.save('no-login');
    throw new Error('login screen never appeared');
  }
  async shot() {
    const r = await this.rect(`document.getElementById('canvas')`);
    const { data } = await this.cmd('Page.captureScreenshot', { format: 'png', captureBeyondViewport: false,
      clip: { x: r.x + r.sx, y: r.y + r.sy, width: r.w, height: r.h, scale: 1 } });
    return Buffer.from(data, 'base64');
  }
  async cells() {
    await this.ev(`document.getElementById('canvas').scrollIntoView({block:'center'})`);
    return cellsOf(decodePng(await this.shot()));
  }
  async hook() { return this.ev(`window.codamState ? JSON.parse(JSON.stringify(window.codamState)) : null`); }
  async phase() { const h = await this.hook(); return h?.phase ?? classify(await this.cells()); }
  async save(name) {
    try {
      const { data } = await this.cmd('Page.captureScreenshot', { format: 'png' });
      fs.writeFileSync(path.join(OUT, `${this.label}-${name}.png`), Buffer.from(data, 'base64'));
    } catch {}
  }

  // --- input ---
  async key(k, hold = true) {
    const enter = k === 'Enter';
    const o = { key: k, code: enter ? 'Enter' : /\d/.test(k) ? 'Digit' + k : 'Key' + k.toUpperCase(),
                windowsVirtualKeyCode: enter ? 13 : k.toUpperCase().charCodeAt(0) };
    await this.cmd('Input.dispatchKeyEvent', { type: 'keyDown', ...o, text: enter ? '\r' : k });
    if (hold) { await sleep(90); await this.frames(2); }
    await this.cmd('Input.dispatchKeyEvent', { type: 'keyUp', ...o });
    if (hold) await this.frames(2); else await sleep(250);
  }
  async click(x, y) {
    await this.cmd('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y });
    await this.cmd('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'left', clickCount: 1, buttons: 1 });
    await sleep(90); await this.frames(2);
    await this.cmd('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'left', clickCount: 1 });
    await this.frames(2);
  }
  async tap(x, y) {
    await this.cmd('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: [{ x, y }] });
    await sleep(60); await this.frames(2);
    await this.cmd('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] });
    await sleep(160); await this.frames(2);
  }
  async cellPoint(cx, cy) {
    await this.ev(`document.getElementById('canvas').scrollIntoView({block:'center'})`);
    const r = await this.rect(`document.getElementById('canvas')`);
    return [r.x + (cx + 0.5) * r.w / COLS, r.y + (cy + 0.5) * r.h / ROWS];
  }
}

// --- input methods ------------------------------------------------------------
// A step is {key, cell}: the keyboard key, and where that control is drawn.
const step = (key, cx, cy) => ({ key, cell: [cx, cy] });

async function press(b, method, s) {
  if (method === 'keyboard') return b.key(s.key);
  if (method === 'shorttap') return b.key(s.key, false);
  if (method === 'mouse') {                  // where the game says the control is
    const t = (await b.hook())?.targets?.find(t => t.name.toLowerCase() === s.key.toLowerCase());
    return b.click(...(t ? [t.x + t.w / 2, t.y + t.h / 2] : await b.cellPoint(...s.cell)));
  }
  // touch: an on-page button if the page offers one, else a tap on the canvas.
  const label = s.key === 'Enter' ? 'enter' : s.key;
  const find = `[...document.querySelectorAll('button[data-key],#pad button')].find(e=>
      e.offsetParent && (e.dataset.key||e.textContent).trim().toLowerCase()===${JSON.stringify(label.toLowerCase())})`;
  if (await b.ev(`(()=>{const e=${find};if(e)e.scrollIntoView({block:'nearest'});return !!e})()`)) {
    const r = await b.rect(find);
    return b.tap(r.x + r.w / 2, r.y + r.h / 2);
  }
  b.missing.add(s.key);                      // no button: all that is left is the canvas
  return b.tap(...await b.cellPoint(...s.cell));
}

async function startOverlay(b, method) {
  const visible = `(()=>{const e=document.getElementById('start');return !!(e&&e.offsetParent!==null)})()`;
  if (!await b.ev(visible)) return;
  await sleep(400);                         // let the runtime finish starting
  await b.ev(`document.getElementById('start').scrollIntoView({block:'center'})`);
  const r = await b.rect(`document.getElementById('start')`);
  const p = [r.x + r.w / 2, r.y + r.h / 2];
  if (method === 'touch') await b.tap(...p); else await b.click(...p);
  await sleep(200);
}

// From the login screen to "choose a project".  Touch cannot type a name.
async function login(b, method, name) {
  if (method !== 'touch') for (const ch of name) await b.key(ch, method !== 'shorttap');
  await press(b, method, step('Enter', 33, 20));
  await press(b, method, step('Enter', 33, 20));
  await sleep(1800);                         // boot text
  await press(b, method, step('Enter', 8, 17));
  if (!b.view.mobile) await press(b, method, step('i', 13, 5)); // a desk opens on its icons
  await press(b, method, step('Enter', 24, 22));
}

function lossSteps() {
  const s = [step('1', 20, 8), step('v', 13, 32)];
  for (let i = 0; i < 12; i++) s.push(step('e', 91, 32));
  return s;
}

function winSteps(seed, ...how) {
  const keys = execFileSync(SOLVE, [String(seed), ...how, ...(COMBAT ? ['--new-combat'] : [])]).toString().trim().split(' ').slice(2);
  const out = []; let phase = 'select', projects = 0;
  for (let i = 0; i < keys.length; i++) {
    const k = keys[i];
    if (phase === 'select') { out.push(step(k, 20, 8 + (+k - 1) * 6)); phase = 'encounter'; }
    else if (phase === 'upgrade') { out.push(step(k, 20, 9 + (+k - 1) * 6)); phase = 'select'; }
    else if (k === 'e') { out.push(step(k, 91, 32)); phase = ++projects < 3 ? 'upgrade' : 'done'; }
    else if (/\d/.test(k)) out.push(step(k, (+k - 1) * 52 + 26, 5));
    else if (k === 'c') out.push(step(k, 44, 14));
    else out.push(step(k, 13 + 'vgs'.indexOf(k) * 26, 32));
  }
  return out;
}

async function play(b, method, goal, name) {
  await b.load(method);
  await login(b, method, name);
  const seed = (await b.hook())?.seed ?? 1;
  const steps = goal === 'win' ? winSteps(seed) : lossSteps();
  for (const s of steps) await press(b, method, s);
  await sleep(900);                          // screen shake settles
  const want = goal === 'win' ? 'summary' : 'blackhole';
  const got = await b.phase();
  const missing = b.missing.size ? `; no on-screen button for: ${[...b.missing].join(' ')}` : '';
  return { ok: got === want, got, want, missing };
}

// --- checks -------------------------------------------------------------------
const results = [], errors = new Map(), external = new Map();
const check = (row, ok, name, detail = '') => results.push({ row, ok, name, detail });

async function withBrowser(view, label, fn) {
  const b = new Browser(view, label);
  let timer;
  try {
    await b.open();
    await Promise.race([fn(b), new Promise((_, rej) => { timer = setTimeout(() => rej(new Error('timeout')), 100000); })]);
  } finally {
    clearTimeout(timer);
    for (const e of b.errors) errors.set(e, label);
    for (const u of b.external) external.set(u, label);
    b.close();
  }
}

const cases = [];
const add = (row, name, view, fn) => cases.push({ row, name, view, fn });

for (const view of [DESKTOP, PHONE]) add('browser', `${view.name}-layout`, view, async b => {
  await b.load();
  await b.save('login');
  const m = await b.ev(`(()=>{const q=s=>document.querySelector(s),r=e=>e&&e.offsetParent?e.getBoundingClientRect():null;
    const c=r(q('#canvas')),p=r(q('#pad'));
    return {vw:innerWidth,vh:innerHeight,sw:document.documentElement.scrollWidth,
      meta:!!q('meta[name=viewport]'),c:{x:c.left,y:c.top,w:c.width,h:c.height},
      bw:q('#canvas').width,bh:q('#canvas').height,pad:p&&{bottom:p.bottom,h:p.height}}})()`);
  const bad = [];
  if (view.mobile && m.vw !== view.w) bad.push(`page is laid out ${m.vw}px wide on a ${view.w}px screen (viewport meta ${m.meta ? 'present' : 'missing'})`);
  if (m.sw > m.vw + 1) bad.push(`horizontal scroll (${m.sw} > ${m.vw})`);
  if (m.c.x < -0.5 || m.c.x + m.c.w > Math.min(m.vw, view.w) + 0.5) bad.push(`canvas spans x ${m.c.x.toFixed(0)}..${(m.c.x + m.c.w).toFixed(0)} of ${view.w}`);
  if (m.c.h > view.h) bad.push(`canvas ${m.c.w.toFixed(0)}x${m.c.h.toFixed(0)} is taller than the ${view.h}px viewport`);
  if (Math.abs(m.c.w / m.c.h - m.bw / m.bh) > 0.02) bad.push(`canvas is stretched (${m.bw}x${m.bh} shown ${m.c.w.toFixed(0)}x${m.c.h.toFixed(0)})`);
  if (view.mobile && m.pad && m.pad.bottom - m.c.y > view.h) bad.push('screen and touch buttons do not fit together');
  check('browser', !bad.length, `${view.name} ${view.w}x${view.h} no cropping`,
        bad.join('; ') || `canvas ${m.c.w.toFixed(0)}x${m.c.h.toFixed(0)}, ${(m.c.w / ((await b.hook())?.cols ?? COLS)).toFixed(1)}px per column`);
});

for (const [view, method] of [[DESKTOP, 'keyboard'], [DESKTOP, 'mouse'], [PHONE, 'touch']])
  for (const goal of ['win', 'loss'])
    add('browser', `${view.name}-${method}-${goal}`, view, async b => {
      const r = await play(b, method, goal, 'jdoe');
      await b.save(r.ok ? 'end' : 'stuck');
      check('browser', r.ok, `${view.name} ${method} ${goal}`, r.ok ? '' : `expected ${r.want}, on '${r.got}' screen${r.missing}`);
    });

add('browser', 'desktop-shorttap', DESKTOP, async b => {
  const r = await play(b, 'shorttap', 'loss', 'jdoe');
  await b.save(r.ok ? 'end' : 'stuck');
  check('browser', r.ok, 'desktop short key taps all register',
        r.ok ? '' : `after a loss run of 0ms taps: expected ${r.want}, on '${r.got}' screen`);
});

add('browser', 'desktop-keycaps', DESKTOP, async b => {
  await b.load();
  const down = () => b.ev(`[...document.querySelectorAll('.deck i.down')].map(e=>e.dataset.cap).join()`);
  const key = (type, k, code) => b.cmd('Input.dispatchKeyEvent', { type, key: k, code, text: type === 'keyDown' && k.length === 1 ? k : undefined });
  const bad = [];
  for (const [k, code, cap] of [['g', 'KeyG', 'G'], ['1', 'Digit1', '1'], ['Backspace', 'Backspace', 'BACK'], ['Shift', 'ShiftRight', 'SHIFT2']]) {
    await key('keyDown', k, code); await sleep(200);
    const held = await down();
    await key('keyUp', k, code); await sleep(200);
    const after = await down();
    if (held !== cap || after) bad.push(`${code}: held '${held}', then '${after}'`);
  }
  // Every key sounds as it goes down and again as it comes up, however fast.
  const played = () => b.ev('codamAudio.played');
  const n0 = await played();
  for (const k of 'qwertyuiop') { await key('keyDown', k, 'Key' + k.toUpperCase()); await key('keyUp', k, 'Key' + k.toUpperCase()); }
  await key('keyDown', 'Shift', 'ShiftLeft'); await key('keyUp', 'Shift', 'ShiftLeft'); await sleep(400);
  const heard = await played() - n0;
  if (heard !== 22) bad.push(`11 fast keys made ${heard} sounds, not 22`);
  // A mouse on the screen clicks like a mouse, and leaves the keyboard alone.
  const heardNow = () => b.ev('JSON.stringify(codamAudio.heard)');
  const box = await b.rect(`document.querySelector('.hot[data-key=Enter]')`);
  const was = JSON.parse(await heardNow());
  await b.ev(`(window.moved=[],new MutationObserver(l=>l.forEach(m=>m.target.classList.contains('down')&&moved.push(m.target.dataset.cap)))
    .observe(document.querySelector('.deck'),{subtree:true,attributes:true,attributeFilter:['class']}),0)`);
  await b.click(box.x + box.w / 2, box.y + box.h / 2); await sleep(300);
  if (await b.ev('moved.join()')) bad.push(`clicking continue moves the key ${await b.ev('moved.join()')}`);
  const now = JSON.parse(await heardNow()), more = n => (now[n] || 0) - (was[n] || 0);
  if (more('mouse') !== 1 || more('mouseUp') !== 1) bad.push(`a click made ${more('mouse')}+${more('mouseUp')} mouse sounds, not 1+1`);
  if (more('wide') || more('wideUp') || more('key')) bad.push('a mouse click also sounds like a key');
  // A press on a drawn key types it, and holds it down until it is let go.
  const r = await b.rect(`document.querySelector('.deck i[data-cap=J]')`);
  await b.ev(`codamKeysSent=[],Module._codam_click=(f=>c=>{codamKeysSent.push(c);f(c)})(Module._codam_click),0`);
  const at = { x: r.x + r.w / 2, y: r.y + r.h / 3, button: 'left', clickCount: 1 };
  await b.cmd('Input.dispatchMouseEvent', { type: 'mousePressed', ...at }); await sleep(250);
  const pressed = await down();
  await b.cmd('Input.dispatchMouseEvent', { type: 'mouseReleased', ...at }); await sleep(250);
  if (pressed !== 'J' || await down()) bad.push(`drawn J: held '${pressed}', then '${await down()}'`);
  if (await b.ev('codamKeysSent.join()') !== '106') bad.push('drawn J does not type a j');
  check('browser', !bad.length, 'drawn keyboard follows the player', bad.join('; '));
});

add('browser', 'desktop-pointer', DESKTOP, async b => {
  await b.load();
  const at = () => b.ev(`(()=>{const p=document.querySelector('.ptr').getBoundingClientRect(),m=codamMouse;
    return {x:p.left,y:p.top,turned:m.turned,ticks:codamAudio.heard.tick||0}})()`);
  const move = (x, y) => b.cmd('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y });
  const bad = [];
  await move(500, 200); await sleep(300);
  const from = await at();
  for (let i = 1; i <= 10; i++) { await move(500 + i * 20, 200 + i * 10); await b.frames(1); }
  await sleep(600);
  const to = await at();
  if (Math.abs(to.x - 700) > 3 || Math.abs(to.y - 300) > 3) bad.push(`pointer at ${to.x},${to.y}, not 700,300`);
  if (to.turned - from.turned < 1) bad.push(`ball turned ${(to.turned - from.turned).toFixed(2)}`);
  const ticks = to.ticks - from.ticks;
  if (ticks < 1 || ticks > 6) bad.push(`the ball ticked ${ticks} times over 220 pixels`);
  await sleep(400);
  if ((await at()).ticks !== to.ticks) bad.push('the ball still ticks after the mouse stopped');
  check('browser', !bad.length, 'pointer and trackball follow the mouse', bad.join('; '));
});

add('browser', 'desktop-full', DESKTOP, async b => {
  await b.load();                            // load() presses the power button
  await sleep(300);
  const full = () => b.ev('!!document.fullscreenElement');
  const bad = [];
  if (!await full()) bad.push('powering on does not go full screen');
  await b.key('j'); await b.key('Enter'); await b.key('Enter'); await sleep(1800); await b.key('Enter');
  for (const want of [false, true]) {
    await b.key('w'); await b.key('4'); await sleep(500);
    if (await full() !== want) bad.push(`View > Full screen does not turn it ${want ? 'on' : 'off'}`);
  }
  check('browser', !bad.length, 'game runs full screen', bad.join('; '));
});

for (const [view, method] of [[DESKTOP, 'mouse'], [PHONE, 'touch']])
  add('browser', `${view.name}-lost-run`, view, async b => {
    await b.load(method);
    await login(b, method, 'jdoe');
    const offered = async () => (await b.hook()).targets.some(t => t.name === 'x');
    const bad = [];
    // On 6 boards in 100 these presses only lose the run on its very last day, so
    // there is nothing left to end: deal again.  Five in a row is not luck.
    for (let deal = 0; deal < 5 && !await offered(); deal++) {
      if (deal) { await sleep(900); await press(b, method, step('r', 46, 23)); await sleep(500); }
      await press(b, method, step('1', 20, 8)); await press(b, method, step('v', 13, 32));
      if (await offered()) bad.push('offers to end a run that can still be won');
      for (let i = 0; i < 12 && !await offered() && await b.phase() === 'encounter'; i++) await press(b, method, step('e', 91, 32));
    }
    await b.save('lost');
    if (!await offered() || await b.phase() !== 'encounter') bad.push('a lost run is not offered an end');
    const day = (await b.hook()).day;
    await press(b, method, step('x', 46, 23)); await sleep(900);
    await b.save('ended');
    if (await b.phase() !== 'blackhole' || (await b.hook()).day !== day) bad.push('ending it does not show what happened');
    await press(b, method, step('r', 46, 23)); await sleep(500);
    if (await b.phase() !== 'select' || (await b.hook()).day !== 0) bad.push('running it again does not go straight to the projects');
    check('browser', !bad.length, `${view.name} lost run can be ended`, bad.join('; '));
  });

for (const [view, method] of [[DESKTOP, 'mouse'], [PHONE, 'touch']])
  add('browser', `${view.name}-bonus`, view, async b => {
    await b.load(method);
    await login(b, method, 'jdoe');
    const bad = [], day = async () => (await b.hook()).day;
    let started = false, free = false;
    for (const s of winSteps((await b.hook()).seed, '--bonus')) {
      if (s.key === '3' && !started && await b.phase() === 'encounter') { // not project 3
        started = true;
        await b.save('bonus');
      }
      const first = started && await b.phase() === 'select', from = await day();
      await press(b, method, s);
      if (first) { // the project is open: its first command is on the house
        await b.save('free');
        await press(b, method, step('v', 13, 32));
        if (await day() !== from) bad.push('make -j does not make the first command free');
        await press(b, method, step('v', 13, 32));
        if (COMBAT) await press(b, method, step('v', 13, 32)); // there a whole day is free, unless it is stolen
        if (COMBAT ? await day() <= from : await day() !== from + 1) bad.push('the command after the free one does not cost its day');
        free = true;
        break;
      }
    }
    if (!started || !free) bad.push('the bonus part never came up');
    if (b.missing.size) bad.push(`no on-screen button for: ${[...b.missing].join(' ')}`);
    check('browser', !bad.length, `${view.name} bonus part earns make -j`, bad.join('; '));
  });

for (const [view, method] of [[DESKTOP, 'mouse'], [PHONE, 'touch']])
  add('browser', `${view.name}-hack`, view, async b => {
    await b.load(method);
    await login(b, method, 'jdoe');
    const bad = [], find = async n => (await b.hook()).targets.find(t => t.name === n);
    await press(b, method, step('1', 20, 8));
    if (await find('d')) bad.push('a hack is offered before any work');
    // Not every board stops one progress short: play on until one does.
    for (let i = 0; i < 150 && !await find('d'); i++) {
      const phase = await b.phase();
      const k = phase === 'blackhole' || phase === 'summary' ? 'r' : phase !== 'encounter' ? '1'
        : await find('3') ? 'e' : ['1', 'v', 'g', 's', '2', 'v', 'g', 's'][i % 8];
      await press(b, method, step(k, 13, 32));
    }
    const day = (await b.hook()).day, t = await find('d');
    await b.save('hack');
    if (!t) bad.push('no hack was ever offered');
    else {
      const at = [t.x + t.w / 2, t.y + t.h / 2];
      await (method === 'touch' ? b.tap(...at) : b.click(...at));
      await sleep(300);
      await b.save('hacked');
      if (await find('d')) bad.push('a second hack is offered');
      if ((await b.hook()).day !== day) bad.push('the hack cost a day');
    }
    check('browser', !bad.length, `${view.name} a bug can be hacked once, for no day`, bad.join('; '));
  });

for (const [view, method] of [[DESKTOP, 'mouse'], [PHONE, 'touch']])
  add('browser', `${view.name}-folder`, view, async b => {
    await b.load(method);
    await login(b, method, 'jdoe');
    const bad = [], find = async n => (await b.hook()).targets.find(t => t.name === n);
    const go = async n => {
      const t = await find(n);
      if (!t) { bad.push(`nothing to click for ${n}`); return; }
      const at = [t.x + t.w / 2, t.y + t.h / 2];
      await (method === 'touch' ? b.tap(...at) : b.click(...at));
      await sleep(200);
    };
    await b.save('folder');
    await go('5');                           // milestone_3 is shut
    await b.save('locked');
    if (await b.phase() !== 'select') bad.push('a locked milestone opens something');
    await go('2');
    if (await b.phase() !== 'encounter') bad.push('a project does not open');
    if (!view.mobile) {                      // the project has the whole screen
      if (await find('p') || await find('y')) bad.push('the desktop still shows around an open project');
      await go('Esc');
      if (!await find('p')) bad.push('closing it does not show the desktop');
      if (await find('v')) bad.push('commands can be run from the desktop');
      await go('p');
      await b.save('running');
      await b.key('p');
      if (await find('p') || !await find('v')) bad.push('the open project does not come back');
      await sleep(400);
    }
    await sleep(1500);                       // let the output finish typing
    await go('?');
    await b.save('tips');
    if ((await b.hook()).phase !== 'encounter') bad.push('asking about the commands leaves the project');
    await go('?');
    await b.save('open');
    if ((await b.hook()).day !== 0) bad.push('looking around cost a day');
    check('browser', !bad.length, `${view.name} milestone folder opens a project`, bad.join('; '));
  });

add('browser', 'desktop-desk', DESKTOP, async b => {
  await b.load();
  const names = async () => (await b.hook()).targets.map(t => t.name);
  const bad = [];
  await b.key('j'); await b.key('Enter'); await b.key('Enter'); await sleep(1800); await b.key('Enter');
  if ((await names()).includes('Enter')) bad.push('a run does not open on the bare desktop');
  await b.key('Enter');                      // opens the mail and nothing more
  if (await b.phase() !== 'milestone' || !(await names()).includes('Enter')) bad.push('Enter on the desktop does not stop at the mail');
  await b.key('Enter');
  if (await b.phase() !== 'select') bad.push('Enter in the mail does not go on to the projects');
  check('browser', !bad.length, 'desktop opens one thing at a time', bad.join('; '));
});

// Eval Points and gear: today's game only, and only between runs.
for (const [view, method] of [[DESKTOP, 'mouse'], [PHONE, 'touch']])
  add('browser', `${view.name}-gear`, view, async b => {
    const bad = [], find = async n => (await b.hook()).targets.find(t => t.name === n);
    const go = async n => {
      const t = await find(n);
      if (!t) { bad.push(`nothing to click for ${n}`); return; }
      const at = [t.x + t.w / 2, t.y + t.h / 2];
      await (method === 'touch' ? b.tap(...at) : b.click(...at));
      await sleep(250);
    };
    const key = `codam.save.${COMBAT ? 'new-combat-' : ''}student`;
    const saved = () => b.ev(`Object.fromEntries((localStorage['${key}']||'').trim().split('\\n').map(l=>l.split('=')))`);
    const untilOver = async () => {
      for (let i = 0; i < 16 && await b.phase() === 'encounter'; i++) await press(b, method, step('e', 91, 32));
      await sleep(900);
    };
    // Somebody who has played before, with enough for the mug and no more.
    await b.load(method);
    await b.ev(`localStorage['${key}']='runs=1\\nblackholed=1\\neval_points=40\\nep_earned=40\\nlast_login=Mon\\n'`);
    await b.load(method);
    for (let i = 0; i < 6 && await b.phase() !== 'milestone'; i++) { await press(b, method, step('Enter', 33, 20)); await sleep(300); }
    if (COMBAT) {
      if (await find('g')) bad.push('the new combat has a gear locker');
      return check('browser', !bad.length, `${view.name} has no gear locker`, bad.join('; '));
    }
    await go('g'); await b.save('locker');
    await go('6'); await go('Enter');
    let now = await saved();
    if (now.eval_points !== '40' || (now.gear_owned || '0') !== '0') bad.push('the dearest item can be had for 40 EP');
    await go('1'); await go('Enter'); await b.save('bought');
    now = await saved();
    if (now.gear_owned !== '1' || now.gear_equipped !== '1' || now.eval_points !== '10') bad.push(`after buying the mug: ${JSON.stringify(now)}`);
    await go('Enter');
    if ((await saved()).gear_equipped !== '0') bad.push('it cannot be taken off');
    await go('Enter'); await go('Esc');
    if (!view.mobile) await go('i');
    await go('Enter');
    if (await b.phase() !== 'select' || await find('g')) bad.push('the locker is still open once the run has started');
    await go('1'); await untilOver();        // nothing was run: that evaluation is free
    if (await b.phase() !== 'encounter') bad.push('an evaluation with no command run cost a day');
    await press(b, method, step('v', 13, 32)); await untilOver();
    if (await b.phase() !== 'blackhole' || (await b.hook()).day !== 13) bad.push(`with the mug a lost run ends on day ${(await b.hook()).day}, not 13`);
    await go('g'); await b.save('after');
    if (!await find('6')) bad.push('the locker does not open after a lost run');
    await go('Esc');
    if (!await find('r') || await find('6')) bad.push('closing it does not go back');
    await go('r');
    // A won run pays 3 a bug, 10 a project, 20 for the milestone, 4 a day left.
    const had = +(await saved()).eval_points;
    for (const s of winSteps((await b.hook()).seed)) await press(b, method, s);
    await sleep(900); await b.save('paid');
    const due = 6 * 3 + 3 * 10 + 20 + 4 * (13 - (await b.hook()).day), paid = +(await saved()).eval_points - had;
    if (await b.phase() !== 'summary' || paid !== due) bad.push(`a won run paid ${paid} EP, not ${due} (on ${await b.phase()})`);
    check('browser', !bad.length, `${view.name} Eval Points buy gear that works`, bad.join('; '));
  });

// The daily rules: a switch in the settings of today's game.
for (const [view, method] of [[DESKTOP, 'mouse'], [PHONE, 'touch']])
  add('browser', `${view.name}-daily`, view, async b => {
    const bad = [], find = async n => (await b.hook()).targets.find(t => t.name === n);
    const go = async n => {
      const t = await find(n);
      if (!t) { bad.push(`nothing to click for ${n}`); return; }
      const at = [t.x + t.w / 2, t.y + t.h / 2];
      await (method === 'touch' ? b.tap(...at) : b.click(...at));
      await sleep(250);
    };
    const saves = () => b.ev(`Object.keys(localStorage).filter(k=>k.startsWith('codam.save')).sort().join(' ')`);
    const toMail = async () => {
      for (let i = 0; i < 6 && await b.phase() !== 'milestone'; i++) { await press(b, method, step('Enter', 33, 20)); await sleep(300); }
    };
    await b.load(method);
    await toMail();
    await go('o');
    if (COMBAT) {
      if (await find('7')) bad.push('the new combat offers the daily rules');
      return check('browser', !bad.length, `${view.name} has no daily rules`, bad.join('; '));
    }
    if ((await b.hook()).boost !== '') bad.push('today\'s game has a fast command');
    await go('7'); await b.save('switched');
    if (!(await b.hook()).boost) bad.push('the switch does nothing');
    await b.load(method);                    // it is remembered
    await toMail();
    if (!(await b.hook()).boost) bad.push('the switch is forgotten after a reload');
    if (!view.mobile) await go('i');
    await go('Enter');
    // Win it the best way, calls and all, with nothing but the pointer.
    let called = 0;
    for (const s of winSteps((await b.hook()).seed, '--daily')) {
      if (s.key === 'c') {
        if (!called++) await b.save('unsure');
        await go('c');
        if (called === 1) await b.save('sure');
      } else await press(b, method, s);
    }
    await sleep(900); await b.save('won');
    if (!called) bad.push('the best line never calls a bug');
    if (await b.phase() !== 'summary') bad.push(`the best line ends on ${await b.phase()}`);
    if (await saves() !== 'codam.save.daily-student') bad.push(`saved as: ${await saves()}`);
    // Off again: today's game from the next run on, with a record of its own.
    await go('r');
    if (!(await b.hook()).boost) bad.push('the next run lost the daily rules');
    if (!view.mobile && !await find('o')) await go('Esc');
    if (!view.mobile) await go('p');
    await go('1');
    if (view.mobile) await go('o'); else { await go('Esc'); await go('o'); }
    await go('7'); await b.save('nextrun');
    if (!(await b.hook()).boost) bad.push('the rules changed in the middle of a run');
    await go('Esc');
    if (!view.mobile && await find('t')) await go('t');
    for (let i = 0; i < 30 && await b.phase() !== 'blackhole'; i++) await press(b, method, step(i ? 'e' : 'v', 91, 32));
    await sleep(900);
    await go('r');
    const h = await b.hook();
    if (h.boost !== '' || h.runs !== 0) bad.push(`after switching off: fast "${h.boost}", ${h.runs} runs`);
    check('browser', !bad.length, `${view.name} daily rules can be switched on and won`, bad.join('; '));
  });

// After a reload, does the login screen (or hook) know about an earlier run?
async function recordShown(b, name) {
  await b.load();
  for (const ch of name) await b.key(ch);
  await b.key('Enter');
  await sleep(500);
  const h = await b.hook();
  if (h && h.runs !== undefined) return h.runs > 0;
  return rowCount(await b.cells(), 19, 28, 70) > 5; // "Last login: ..."
}

add('persistence', 'reload', DESKTOP, async b => {
  const r = await play(b, 'keyboard', 'loss', 'alice');
  if (!r.ok) return check('persistence', false, 'record survives reload', `could not finish a run first (on '${r.got}')`);
  const kept = await recordShown(b, 'alice');
  await b.save('alice-after-reload');
  check('persistence', kept, 'record survives reload', kept ? '' : 'no "Last login" for alice after reload');
  // The two versions keep apart: one counts days, the other commands.
  const keys = await b.ev(`Object.keys(localStorage).filter(k => k.startsWith('codam.save.')).join(' ')`);
  const mine = keys.split(' ').filter(Boolean).every(k => k.startsWith('codam.save.new-combat-') === COMBAT);
  check('persistence', !!keys && mine, 'each version keeps its own record', mine ? '' : keys);
  const other = await recordShown(b, 'bob');
  check('persistence', kept && !other, 'logins stay separate (bob after alice)',
        !kept ? 'cannot be shown: no record persisted at all' : other ? 'bob is shown a record' : '');
});

add('persistence', 'bleed', DESKTOP, async b => {
  const r = await play(b, 'keyboard', 'loss', '');   // empty login == "student"
  if (!r.ok) return check('persistence', false, 'new login does not inherit the student record', `could not finish a run first (on '${r.got}')`);
  const kept = await recordShown(b, 'student');
  const bled = await recordShown(b, 'carol');
  await b.save('carol');
  check('persistence', kept && !bled, 'new login does not inherit the student record',
        !kept ? 'cannot be shown: no record persisted at all' : bled ? "carol is shown student's record" : '');
});

add('persistence', 'fresh-sessions', DESKTOP, async first => {
  const sig = async b => {
    await b.load();
    await login(b, 'keyboard', 'jdoe');
    await b.key('1');
    await sleep(900);
    const h = await b.hook();
    if (h?.seed !== undefined) return 'seed ' + h.seed;
    const c = await b.cells();
    // Bug symptoms (rows 4-8) and starting skill (row 29), coarsely.
    return [4, 5, 6, 7, 8, 29].map(y => Array.from({ length: COLS }, (_, x) =>
      Math.round(c.lit[y * COLS + x] * 8)).join('')).join('|');
  };
  const seen = [await sig(first)];
  for (let i = 1; i < 3; i++) await withBrowser(DESKTOP, 'fresh' + i, async b => { seen.push(await sig(b)); });
  const differ = new Set(seen).size > 1;
  check('persistence', differ, 'fresh sessions differ', differ ? '' : '3 fresh browsers were dealt the identical first board');
});

// --- run ----------------------------------------------------------------------
fs.mkdirSync(OUT, { recursive: true });
await new Promise(r => server.listen(0, '127.0.0.1', r));
const todo = cases.filter(c => c.name.includes(ONLY));
let next = 0;
await Promise.all(Array.from({ length: Math.min(JOBS, todo.length) }, async () => {
  while (next < todo.length) {
    const c = todo[next++], t = Date.now();
    try { await withBrowser(c.view, c.name, c.fn); }
    catch (e) { check(c.row, false, c.name, 'did not complete: ' + e.message); }
    if (process.env.WEB_TIMING) console.error(c.name, ((Date.now() - t) / 1000).toFixed(1) + 's');
  }
}));
const list = m => [...m].slice(0, 3).map(([k, v]) => `${k} [${v}]`).join(' | ');
check('browser', !errors.size, 'no console errors', list(errors));
check('browser', !external.size, 'no external requests', list(external));
results.sort((a, b) => (a.row + a.name).localeCompare(b.row + b.name));
for (const r of results) console.log(`CHECK ${r.row} ${r.ok ? 'PASS' : 'FAIL'} ${r.name}${r.detail ? ' -- ' + r.detail : ''}`);
await sleep(700);
server.close();
process.exit(results.every(r => r.ok) ? 0 : 1);
