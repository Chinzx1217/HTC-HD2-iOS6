// node base_test.js   repair\base.js in a bare world where everything newer than ES5 has been taken away; and all three files must be readable for an ES5 engine
const fs = require('fs'), vm = require('vm'), path = require('path'), R = path.dirname(__dirname) + '/repair/';
const acorn = require(process.argv[2]);
for (const f of ['css.js', 'base.js', 'page.js']) acorn.parse(fs.readFileSync(R + f, 'utf8'), {ecmaVersion: 5, allowReserved: 'never'});
console.log('css.js, base.js, page.js: ES5 only');
const c = vm.createContext({setTimeout, clearTimeout, console});
vm.runInContext(`
var window = this, document = {}, log = [], bad = 0;
(function () {
  var keep = {Object: 'create defineProperty defineProperties getOwnPropertyNames getOwnPropertyDescriptor getPrototypeOf keys freeze seal preventExtensions isExtensible isFrozen isSealed', Array: 'isArray', String: 'fromCharCode',
    Number: 'MAX_VALUE MIN_VALUE NaN NEGATIVE_INFINITY POSITIVE_INFINITY', Math: 'E LN2 LN10 LOG2E LOG10E PI SQRT1_2 SQRT2 abs acos asin atan atan2 ceil cos exp floor log max min pow random round sin sqrt tan'};
  var P = {Array: 'constructor toString toLocaleString join pop push concat reverse shift unshift slice splice sort filter forEach some every map indexOf lastIndexOf reduce reduceRight length',
    String: 'constructor toString valueOf charAt charCodeAt concat indexOf lastIndexOf match replace search slice split substring substr toLowerCase toUpperCase trim localeCompare length'};
  Object.keys(keep).forEach(function (k) { Object.getOwnPropertyNames(window[k]).forEach(function (n) { if (!/^(length|name|prototype|arguments|caller)$/.test(n) && keep[k].split(' ').indexOf(n) < 0) delete window[k][n]; }); });
  Object.keys(P).forEach(function (k) { Object.getOwnPropertyNames(window[k].prototype).forEach(function (n) { if (P[k].split(' ').indexOf(n) < 0) delete window[k].prototype[n]; }); });
  'Promise Symbol Map Set WeakMap WeakSet WeakRef globalThis Reflect Proxy queueMicrotask'.split(' ').forEach(function (n) { delete window[n]; });
}());`, c);
vm.runInContext(fs.readFileSync(R + 'base.js', 'utf8'), c);
vm.runInContext(`
function is(a, b, n) { if (JSON.stringify(a) !== JSON.stringify(b)) { bad++; console.log('WRONG', n, JSON.stringify(a), JSON.stringify(b)); } }
is(typeof Promise + typeof Map + typeof Symbol, 'functionfunctionundefined', 'there');
is(Object.assign({a: 1}, null, {b: 2}), {a: 1, b: 2}, 'assign'); is(Object.entries({a: 1}), [['a', 1]], 'entries'); is(Object.fromEntries(new Map([['a', 1]])), {a: 1}, 'fromEntries');
is([1, [2, [3]]].flat(), [1, 2, [3]], 'flat'); is([1, 2, 3].find(function (x) { return x > 1; }), 2, 'find'); is([NaN].includes(NaN), true, 'includes'); is([1, 2, 3].fill(0, 1), [1, 0, 0], 'fill'); is([1, 2].at(-1), 2, 'at');
is(Array.from('ab'), ['a', 'b'], 'from'); is(Array.from({length: 2}, function (_x, i) { return i; }), [0, 1], 'from2'); is(Array.from(new Set([1, 1, 2])), [1, 2], 'from set');
is('abc'.startsWith('b', 1) && 'abc'.endsWith('bc') && 'abc'.includes('c'), true, 'str'); is('5'.padStart(3, 'ab'), 'ab5', 'pad'); is('ab'.repeat(3), 'ababab', 'repeat'); is('a.a'.replaceAll('.', '$'), 'a$a', 'replaceAll');
is(Array.from('a1b2'.matchAll(/\\d/g)).map(function (m) { return m[0]; }), ['1', '2'], 'matchAll');
is(Math.trunc(-1.5), -1, 'trunc'); is(Math.clz32(1), 31, 'clz'); is(Math.clz32(0x80000000), 0, 'clz2'); is(Math.imul(0xffffffff, 5), -5, 'imul'); is(Math.hypot(3, 4), 5, 'hypot'); is(Math.cbrt(27), 3, 'cbrt');
var m = new Map([[1, 'a'], ['1', 'b'], [NaN, 'c']]), o = {}, fz = Object.freeze({}), seen = [];
m.set(o, 'd').set(fz, 'e'); is([m.size, m.get(1), m.get('1'), m.get(NaN), m.get(o), m.get(fz), m.has({})], [5, 'a', 'b', 'c', 'd', 'e', false], 'map');
m.delete(1); m.forEach(function (v) { seen.push(v); }); is(seen, ['b', 'c', 'd', 'e'], 'order'); is(m.size, 4, 'size'); is(Object.keys(o), [], 'no trace');
var s = new Set([1, 2]), run = []; s.forEach(function (x) { run.push(x); if (x < 5) s.add(x + 2); }); is(run, [1, 2, 3, 4, 5, 6], 'grow while walking');
var it = s.entries(), first = it.next(); is(first, {value: [1, 1], done: false}, 'iterator'); is(typeof it['@@iterator'], 'function', 'iterable');
var big = new Set(), i; for (i = 0; i < 100; i++) big.add(i); var w1 = big.values(); for (i = 0; i < 90; i++) { w1.next(); big.delete(i); } is(big.size, 10, 'big');
var wm = new WeakMap([[o, 1]]); is([wm.get(o), wm.has({}), wm.delete(o), wm.has(o)], [1, false, true, false], 'weak');
var order = [];
setTimeout(function () { order.push('timer'); }, 0);
Promise.resolve(1).then(function (v) { order.push(v); throw new Error('x'); }).catch(function (e) { order.push(e.message); return {then: function (f) { f('thenable'); }}; }).then(function (v) { order.push(v); }).finally(function () { order.push('fin'); });
order.push('sync');
var results = {};
Promise.all([1, Promise.resolve(2)]).then(function (v) { results.all = v; });
Promise.race([new Promise(function () { }), Promise.resolve(3)]).then(function (v) { results.race = v; });
Promise.allSettled([1, Promise.reject(2)]).then(function (v) { results.settled = v; });
Promise.any([Promise.reject(1), Promise.resolve(4)]).then(function (v) { results.any = v; });
setTimeout(function () {
  is(order.filter(function (x) { return x !== 'timer'; }), ['sync', 1, 'x', 'thenable', 'fin'], 'promise order');
  is(results, {all: [1, 2], race: 3, any: 4, settled: [{status: 'fulfilled', value: 1}, {status: 'rejected', reason: 2}]}, 'promise tools');
  console.log(bad ? bad + ' WRONG' : 'base.js: all right');
}, 200);`, c);
