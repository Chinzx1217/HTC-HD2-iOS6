// node css_test.js   small cases of repair\css.js, then the real sheets of the 20 sites (tools\sites20.py get)
const fs = require('fs'), path = require('path'), S = path.dirname(__dirname), css = require(S + '/repair/css.js');
let bad = 0;
function is(src, want) {
  css.forget();
  const got = css.write(css.learn(src));
  if (got !== want) { bad++; console.log('IN  ' + src + '\nGOT ' + got + '\nWANT ' + want); }
}
is(':root{--a:#123;--b:var(--a)}p{color:var(--b)}', 'p{color:#123}');
is('p{color:var(--no,red);width:var(--no)}', 'p{color:red}');
is('p{--c:1px;width:var(--c)}', 'p{width:1px}');
is(':root{--a:var(--a)}p{color:var(--a);margin:0}', 'p{margin:0}');
is('.a{display:flex;justify-content:space-between;align-items:center;flex-direction:column}', '.a{display:-webkit-box;-webkit-box-pack:justify;-webkit-box-align:center;-webkit-box-orient:vertical;-webkit-box-direction:normal}');
is('.a{display:flex;flex-wrap:wrap}', '.a{display:block}');
is('.a{flex:1 1 0%!important}', '.a{-webkit-box-flex:1 !important}');
is('.a{display:grid;grid-template-columns:1fr 1fr}', '.a{display:block}');
is('@layer x{.a{color:red}}@layer a,b;', '.a{color:red}');
is('@supports (display:grid){.a{color:red}}@supports not (display:grid){.b{color:red}}@supports (display:flex){.c{color:red}}', '.b{color:red}\n.c{color:red}');
is('.a{color:red;&:hover{color:blue}.b &{top:0}>i{left:0}@media (width>=600px){color:green}}', '.a{color:red}\n.a:hover{color:blue}\n.b .a{top:0}\n.a >i{left:0}\n@media (min-width:600px){.a{color:green}}');
is('.a:focus-visible,.b{color:red}.c:focus-visible{top:0}', '.b{color:red}');
is(':is(h1,h2) a{top:0}:where(.x){top:0}.a:is(.b .c,.d){top:0}', ':-webkit-any(h1,h2) a{top:0}\n.x{top:0}\n.a.b .c,.a.d{top:0}');
is('.a:not(.b,.c){top:0}', '.a:not(.b):not(.c){top:0}');
is('p{color:rgb(0 0 0/50%);background:#00000080;border-color:hsl(10deg 20% 30%)}', 'p{color:rgba(0,0,0,0.5);background:rgba(0,0,0,0.502);border-color:hsla(10,20%,30%,1)}');
is('p{color:oklch(1 0 0);background:rgba(1,2,3,.5)}', 'p{color:rgb(255,255,255);background:rgba(1,2,3,.5)}');
is(':root{--e:ease}p{transition:top var(--d,.1s)var(--e)0s}', 'p{-webkit-transition:top .1s ease 0s}');
is('p{width:clamp(10px,5vw,20px);height:calc(100% - 10px);top:calc(1rem*2);left:min(100%,600px);font-size:max(1rem,12px)}', 'p{width:16px;height:-webkit-calc(100% - 10px);top:32px;left:100%;font-size:16px}');
is('p{background:linear-gradient(to right,#fff,#000);transform:none}', 'p{background:-webkit-linear-gradient(left,#fff,#000);-webkit-transform:none}');
is('p{background:linear-gradient(180deg,red 0%,blue 10% 20%)}', 'p{background:-webkit-linear-gradient(-90deg,red 0%,blue 10%,blue 20%)}');
is('@keyframes f{from{opacity:0}to{transform:none}}', '@-webkit-keyframes f{from{opacity:0}to{-webkit-transform:none}}');
is('p{margin-inline:auto;padding-block:1px 2px;inset:0;margin-inline-start:3px;inline-size:4px}', 'p{margin-left:auto;margin-right:auto;padding-top:1px;padding-bottom:2px;top:0;right:0;bottom:0;left:0;margin-left:3px;width:4px}');
is('@media (prefers-color-scheme:dark){p{top:0}}@media screen and (prefers-color-scheme:light){p{top:1px}}', '@media screen and (min-width:1px){p{top:1px}}');
is('.a\\:b{content:"}{";top:0}/* } */.c{background:url(data:image/png;base64,AA==)}', '.a\\:b{content:"}{";top:0}\n.c{background:url(data:image/png;base64,AA==)}');
is('.a\\,b{top:0}', '.a\\,b{top:0}');
is('.g{height:100dvh;color:unset;top:unset;padding:env(safe-area-inset-top) max(16px,env(safe-area-inset-left,0px))}', '.g{height:100vh;color:inherit;top:initial;padding:0px 16px}');
is('p{color:color-mix(in srgb,#fff 50%,transparent)}', 'p{color:rgba(255,255,255,0.5)}');
is(':root{--r:1 2 3}.dark{--r:9 9 9}p{color:rgb(var(--r)/var(--o,.5))}', 'p{color:rgba(1,2,3,0.5)}');
console.log(bad ? bad + ' SMALL CASES WRONG' : 'small cases ok');

const D = S + '/out/s20/', LEFT = /var\(|[;{]display:(?:inline-)?(?:flex|grid)|@supports|@layer|[^-]calc\(|\bNaN|undefined|(?:^|[^-\w])(?:clamp|min|max)\(/;
for (const r of JSON.parse(fs.readFileSync(D + 'index.json', 'utf8'))) {
  const html = fs.readFileSync(D + r.key + '.html', 'utf8');
  const list = [...html.matchAll(/<style\b[^>]*>([\s\S]*?)<\/style/gi)].map(m => m[1]).concat(r.sheets.filter(x => x.readable).map(x => fs.readFileSync(D + x.file, 'utf8')));
  css.forget();
  const t0 = Date.now(), trees = list.map(t => css.learn(t)), out = trees.map(t => css.write(t)), all = out.join('\n'), src = list.join('\n');
  const n = (t, x) => (t.match(x) || []).length;
  const o = all.match(new RegExp('.{60}(?:' + LEFT.source + ').{60}', 'g')) || [];
  const depth = out.every(t => { let d = 0; for (const c of t.replace(/"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|\\./g, '')) { if (c === '{') d++; if (c === '}') d--; if (d < 0) return false; } return !d; });
  console.log(r.name.padEnd(13), String(src.length >> 10).padStart(5) + ' KB ->', String(all.length >> 10).padStart(5) + ' KB', String(Date.now() - t0).padStart(5) + ' ms', 'flex', n(src, /display:\s*(?:inline-)?flex/g), 'grid', n(src, /display:\s*(?:inline-)?grid/g), 'var', n(src, /var\(--/g), 'left', o.length, depth ? '' : 'BRACES WRONG', o[0] || '');
}
process.exit(bad ? 1 : 0);
