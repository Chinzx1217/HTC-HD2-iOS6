// node shots.js ACORN.JS TEMPDIR [NAME...]   the 20 sites (tools\sites20.py get) before and after out\repair.js, 320 x 416 points, in the PC's Edge, hidden.
// Edge is made old for this: functions that Safari 6 lacks are deleted, lines of CSS it cannot read are left out, scripts an ES5 engine cannot read and
// modules are left out, also those that a script of the page fetches later. An approximation: the last word has Safari itself. Throwaway profile in TEMPDIR, one page at a time, idle priority.
const fs = require('fs'), http = require('http'), path = require('path'), os = require('os'), {spawn} = require('child_process');
const S = path.dirname(__dirname), D = S + '/out/s20/', css = require(S + '/repair/css.js'), acorn = require(process.argv[2]), TMP = process.argv[3], only = process.argv.slice(4);
const UA = 'Mozilla/5.0 (iPhone; CPU iPhone OS 6_1_6 like Mac OS X) AppleWebKit/536.26 (KHTML, like Gecko) Version/6.0 Mobile/10B500 Safari/8536.25';
os.setPriority(process.pid, os.constants.priority.PRIORITY_LOW);
const repair = fs.readFileSync(S + '/out/repair.js', 'utf8'), sleep = ms => new Promise(r => setTimeout(r, ms)), files = {};

const norm = t => t.replace(/\s+/g, '').replace(/['"]/g, '').toLowerCase();
function old(t) {                                          // only what Safari 6 understands of a sheet
  css.forget();
  const out = [], walk = (n, o) => n.k.forEach(x => {
    if (x.d) { if (/^@import/.test(x.d)) o.push(x.d + ';'); return; }
    if (/^@(-webkit-)?(font-face|keyframes|page)/.test(x.h)) { if (!/^@keyframes/.test(x.h)) o.push(x.h + '{' + x.k.map(y => y.d ? y.d + ';' : y.h + '{' + y.k.map(z => z.d).join(';') + '}').join('') + '}'); return; }
    if (/^@media/.test(x.h)) { if (!/prefers-|width\s*[<>]|hover|pointer|forced|contrast/.test(x.h)) { const p = []; walk(x, p); o.push(x.h + '{' + p.join('') + '}'); } return; }
    if (x.h[0] === '@' || /:is\(|:where\(|:has\(|:focus-(?:visible|within)|::(?:marker|placeholder|backdrop)|:not\([^)]*,/.test(x.h)) return;
    const d = x.k.filter(y => y.d && y.d.slice(0, 2) !== '--' && !/var\(/.test(y.d) && (/^-webkit-|^content\s*:/.test(y.d) || norm(css.line(y.d)) === norm(y.d))).map(y => y.d);
    if (d.length) o.push(x.h + '{' + d.join(';') + '}');
  });
  walk(css.learn(t), out);
  return out.join('\n');
}
const PRELUDE = '<script>(' + function () {
  'Promise Map Set WeakMap WeakSet WeakRef Symbol globalThis fetch Headers Request Response URLSearchParams AbortController AbortSignal IntersectionObserver IntersectionObserverEntry ResizeObserver MutationObserver requestIdleCallback queueMicrotask TextEncoder TextDecoder customElements Reflect Proxy Intl'.split(' ').forEach(function (n) { if (n !== 'Symbol' && n !== 'MutationObserver') delete window[n]; else if (n === 'MutationObserver') { window.WebKitMutationObserver = window[n]; delete window[n]; } });
  [[Object, 'assign entries values fromEntries is hasOwn'], [Array, 'from of'], [Array.prototype, 'find findIndex includes fill flat flatMap at findLast'], [String.prototype, 'includes startsWith endsWith repeat padStart padEnd replaceAll matchAll at'],
    [Element.prototype, 'matches closest remove append prepend before after replaceWith toggleAttribute'], [Document.prototype, 'append prepend'], [NodeList.prototype, 'forEach']].forEach(function (x) { x[1].split(' ').forEach(function (n) { delete x[0][n]; }); });
}.toString() + '())</script>';

async function get(u) {
  try { const r = await fetch(u, {headers: {'User-Agent': UA, 'Accept-Language': 'en-us'}, signal: AbortSignal.timeout(20000)}); return r.ok ? await r.text() : null; } catch (e) { return null; }
}
const es5 = t => { try { acorn.parse(t, {ecmaVersion: 5, allowReserved: true}); return true; } catch (e) { return false; } };

async function build(r, port) {
  let t = fs.readFileSync(D + r.key + '.html', 'utf8');
  const count = {scripts: 0, left: 0}, marks = [], keep = x => { marks.push(x); return '\u0001' + (marks.length - 1) + '\u0002'; };
  const scripts = [...t.matchAll(/<script\b([^>]*)>([\s\S]*?)<\/script\s*>/gi)];
  for (const m of scripts) {
    const type = (/\btype\s*=\s*["']?([^"'\s>]+)/i.exec(m[1]) || [])[1] || '', src = (/\bsrc\s*=\s*["']?([^"'\s>]+)/i.exec(m[1]) || [])[1];
    if (type && !/javascript|ecmascript/i.test(type) && type !== 'module') { t = t.replace(m[0], () => keep(m[0])); continue; }
    count.scripts++;
    const body = type === 'module' ? null : src ? await get(new URL(src.replace(/&amp;/g, '&'), r.url).href) : m[2], ok = body !== null && es5(body);
    if (ok) count.left++;
    t = t.replace(m[0], () => ok ? keep('<script' + m[1].replace(/\s(?:nomodule|integrity|crossorigin)(?:\s*=\s*(?:"[^"]*"|'[^']*'|[^\s>]+))?/gi, '') + '>' + m[2] + '</script>') : '');
  }
  const sheets = Object.fromEntries(r.sheets.map(x => [x.url, x]));
  for (const kind of ['before', 'after']) {
    let p = t.replace(/<link\b[^>]*>/gi, tag => {
      if (!/rel\s*=\s*["']?[^"'>]*stylesheet/i.test(tag)) return /preload|modulepreload/i.test(tag) ? '' : tag;
      const m = /href\s*=\s*["']?([^"'\s>]+)/i.exec(tag), s = m && sheets[new URL(m[1].replace(/&amp;/g, '&').replace(/&#x2f;/gi, '/'), r.url).href];
      if (!s) return '';
      const raw = fs.readFileSync(D + s.file, 'utf8').replace(/url\(\s*["']?(?!data:|https?:|\/\/|#)([^"')]+)["']?\s*\)/g, (_m, u) => { try { return 'url("' + new URL(u, s.url).href + '")'; } catch (e) { return 'none'; } });
      files['/' + kind + '/' + s.file] = ['text/css', old(raw), kind === 'after' && s.readable ? raw : ''];
      return tag.replace(m[1], () => 'http://127.0.0.1:' + port + '/' + kind + '/' + s.file).replace(/\s(?:integrity|crossorigin)(?:\s*=\s*(?:"[^"]*"|'[^']*'|[^\s>]+))?/gi, '');
    });
    if (kind === 'before') p = p.replace(/(<style\b[^>]*>)([\s\S]*?)(<\/style)/gi, (_m, a, b, c) => a + old(b) + c).replace(/(\sstyle\s*=\s*")([^"]*)"/gi, (_m, a, b) => a + b.split(';').filter(x => norm(css.line(x)) === norm(x)).join(';') + '"');
    p = p.replace(/\u0001(\d+)\u0002/g, (_m, i) => marks[i]).replace(/<meta[^>]*Content-Security-Policy[^>]*>/gi, '').replace(/<noscript\b[^>]*>[\s\S]*?<\/noscript>/gi, m => m);
    const head = '<base href="' + r.url + '">' + PRELUDE + (kind === 'after' ? '<script>' + repair.replace('location.hostname', () => JSON.stringify(new URL(r.url).hostname)).replace(/<\/script/g, '<\\/script') + '</script>' : '');
    files['/' + kind + '/' + r.key] = ['text/html; charset=utf-8', /<head\b[^>]*>/i.test(p) ? p.replace(/<head\b[^>]*>/i, m => m + head) : head + p];
  }
  return count;
}

const MEASURE = `(function () {
  var t = (document.body && document.body.innerText || ''), pics = 0, wide = 0, l = document.images, i, r;
  for (i = 0; i < l.length; i++) { r = l[i].getBoundingClientRect(); if (l[i].naturalWidth > 30 && r.width > 30 && r.height > 30) pics++; }
  return JSON.stringify({text: t.replace(/\\s+/g, ' ').length, pics: pics, wide: Math.max(document.documentElement.scrollWidth, document.body ? document.body.scrollWidth : 0), high: document.body ? document.body.scrollHeight : 0, reading: !!document.getElementById('leo-read'),
    ours: [].map.call(document.querySelectorAll('style[data-leo]'), function (x) { return x.textContent.length; }).join(),
    dim: [].slice.call(document.querySelectorAll('h1,h2')).slice(0, 2).map(function (e) { var o = []; for (; e && e.nodeType === 1; e = e.parentNode) { var c = getComputedStyle(e); if (c.opacity !== '1' || c.visibility !== 'visible' || c.display === 'none' || /absolute|fixed/.test(c.position)) o.push(e.nodeName + '.' + String(e.className).slice(0, 40) + ' ' + c.opacity + ' ' + c.visibility + ' ' + c.display + ' ' + c.position); } return o; })});
}())`;

(async () => {
  const server = http.createServer((q, a) => { const f = files[q.url]; a.writeHead(f ? 200 : 404, {'Content-Type': f ? f[0] : 'text/plain'}); a.end(!f ? '' : f.length > 2 && !/^text\/css/.test(q.headers.accept || '') ? f[2] : f[1]); });
  await new Promise(r => server.listen(0, '127.0.0.1', r));
  const port = server.address().port, prof = path.join(TMP, 'edge');
  const edge = spawn('C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe', ['--headless=new', '--mute-audio', '--no-first-run', '--disable-gpu', '--disable-extensions', '--disable-sync', '--disable-features=msEdgeSync', '--disk-cache-size=30000000', '--renderer-process-limit=1', '--user-data-dir=' + prof, '--remote-debugging-port=0', 'about:blank'], {stdio: ['ignore', 'ignore', 'pipe'], windowsHide: true});
  try { os.setPriority(edge.pid, os.constants.priority.PRIORITY_LOW); } catch (e) { }
  const ws = await new Promise((ok, no) => { let s = ''; edge.stderr.on('data', d => { s += d; const m = /ws:\/\/\S+/.exec(s); if (m) ok(m[0]); }); setTimeout(() => no(new Error('no browser: ' + s.slice(0, 300))), 60000); });
  const c = new WebSocket(ws), wait = {}, errors = [];
  let id = 0, sess;
  c.onmessage = e => { const m = JSON.parse(e.data); if (m.id) { wait[m.id](m); delete wait[m.id]; } else if (m.method === 'Fetch.requestPaused') script(m.params); else if (m.method === 'Runtime.exceptionThrown') { const x = m.params.exceptionDetails; errors.push((x.exception && x.exception.description || x.text).split('\n')[0]); } };
  await new Promise(r => { c.onopen = r; });
  const say = (method, params, s) => new Promise(r => { wait[++id] = r; c.send(JSON.stringify({id, method, params, sessionId: s === undefined ? sess : s || undefined})); });
  async function script(p) {                               // what Safari 6 could not read must not run here either
    const h = p.responseHeaders || [], r = p.responseStatusCode ? await say('Fetch.getResponseBody', {requestId: p.requestId}) : null;
    const t = r && r.result ? r.result.base64Encoded ? Buffer.from(r.result.body, 'base64').toString('utf8') : r.result.body : null;
    if (t === null || es5(t)) return say('Fetch.continueRequest', {requestId: p.requestId});
    return say('Fetch.fulfillRequest', {requestId: p.requestId, responseCode: 200, responseHeaders: h.filter(x => /^(content-type|access-control-)/i.test(x.name)), body: Buffer.from('throw new SyntaxError("newer language");').toString('base64')});
  }
  const target = (await say('Target.createTarget', {url: 'about:blank'}, '')).result.targetId;
  sess = (await say('Target.attachToTarget', {targetId: target, flatten: true}, '')).result.sessionId;
  await say('Page.enable', {}); await say('Runtime.enable', {}); await say('Fetch.enable', {patterns: [{resourceType: 'Script', requestStage: 'Response'}]});
  await say('Emulation.setDeviceMetricsOverride', {width: 320, height: 416, deviceScaleFactor: 1, mobile: true});
  await say('Emulation.setUserAgentOverride', {userAgent: UA});
  fs.mkdirSync(S + '/out/shots', {recursive: true});
  const all = {};
  for (const r of JSON.parse(fs.readFileSync(D + 'index.json', 'utf8'))) {
    if (only.length && !only.includes(r.key)) continue;
    const n = await build(r, port), row = all[r.key] = {scripts: n.scripts, readable: n.left};
    for (const kind of ['before', 'after']) {
      errors.length = 0;
      await say('Page.navigate', {url: 'http://127.0.0.1:' + port + '/' + kind + '/' + r.key});
      await sleep(13000);
      const v = await Promise.race([say('Runtime.evaluate', {expression: MEASURE}), sleep(15000)]);
      row[kind] = v && v.result && v.result.result && v.result.result.value ? JSON.parse(v.result.result.value) : {failed: 1};
      row[kind].errors = errors.length;
      row[kind].first = [...new Set(errors)].slice(0, 4).map(x => x.slice(0, 110));
      const p = await Promise.race([say('Page.captureScreenshot', {format: 'jpeg', quality: 60, captureBeyondViewport: true, clip: {x: 0, y: 0, width: 320, height: 900, scale: 1}}), sleep(15000)]);
      if (p && p.result && p.result.data) fs.writeFileSync(S + '/out/shots/' + r.key + '-' + kind + '.jpg', Buffer.from(p.result.data, 'base64'));
    }
    console.log(r.key.padEnd(13), JSON.stringify(row));
  }
  fs.writeFileSync(S + '/out/shots/result' + (only.length ? '-part' : '') + '.json', JSON.stringify(all, null, 1));
  await Promise.race([say('Browser.close', {}, ''), sleep(4000)]);
  server.close();
  await sleep(1500);
  process.exit(0);
})().catch(e => { console.log(e); process.exit(1); });
