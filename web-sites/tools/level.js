// node level.js ACORN.JS < {"name": "script"...}   the oldest edition of the language (5, 6 = 2015 ... 17) that can read each script; nothing is executed
const acorn = require(process.argv[2]);
let s = '';
process.stdin.on('data', d => s += d).on('end', () => {
  const o = {};
  for (const [k, t] of Object.entries(JSON.parse(s))) {
    o[k] = 99;
    for (let v = 5; v <= 17; v++) try { acorn.parse(t, {ecmaVersion: v, allowReserved: true, allowReturnOutsideFunction: true}); o[k] = v; break; } catch (e) { }
  }
  console.log(JSON.stringify(o));
});