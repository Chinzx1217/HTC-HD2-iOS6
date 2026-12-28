// base.js   functions of today's browsers that Safari 6 lacks, put into a page before its own scripts run. ES5 only, everything only where it is missing.
(function (w, d) {
  'use strict';
  if (w.__leoBase) return;
  function hide(o, k, v) {
    try { Object.defineProperty(o, k, {value: v, configurable: true, writable: true, enumerable: false}); } catch (e) { try { o[k] = v; } catch (f) { } }
  }
  function add(o, set) {
    if (o) Object.keys(set).forEach(function (k) { if (!(k in o)) hide(o, k, set[k]); });
  }
  function getter(o, k, f) {
    try { if (o && !(k in o)) Object.defineProperty(o, k, {get: f, configurable: true, enumerable: false}); } catch (e) { }
  }
  function group(f) { try { f(); } catch (e) { } }
  hide(w, '__leoBase', 1);
  var A = Array.prototype, slice = A.slice, SYM = '@@iterator';

  group(function () { add(w, {globalThis: w, self: w}); });

  // ---- language ------------------------------------------------------------------------------------------------------------------------
  group(function () {
    function int(x) { x = Number(x); return x !== x ? 0 : x < 0 ? Math.ceil(x) : Math.floor(x); }
    function from(i, n) { i = int(i); return i < 0 ? Math.max(0, n + i) : Math.min(i, n); }
    function flat(a, depth, out) {
      a.forEach(function (x) { if (depth > 0 && Array.isArray(x)) flat(x, depth - 1, out); else out.push(x); });
      return out;
    }
    add(Object, {
      assign: function (t) {
        var o = Object(t);
        slice.call(arguments, 1).forEach(function (s) { if (s !== null && s !== undefined) Object.keys(Object(s)).forEach(function (k) { o[k] = s[k]; }); });
        return o;
      },
      is: function (a, b) { return a === b ? a !== 0 || 1 / a === 1 / b : a !== a && b !== b; },
      entries: function (o) { return Object.keys(o).map(function (k) { return [k, o[k]]; }); },
      values: function (o) { return Object.keys(o).map(function (k) { return o[k]; }); },
      fromEntries: function (l) { var o = {}; w.Array.from(l).forEach(function (x) { o[x[0]] = x[1]; }); return o; },
      setPrototypeOf: function (o, p) { o.__proto__ = p; return o; },                         // eslint-disable-line no-proto
      getOwnPropertySymbols: function () { return []; },
      hasOwn: function (o, k) { return Object.prototype.hasOwnProperty.call(o, k); },
      getOwnPropertyDescriptors: function (o) { var r = {}; Object.getOwnPropertyNames(o).forEach(function (k) { r[k] = Object.getOwnPropertyDescriptor(o, k); }); return r; }
    });
    add(Function.prototype, {
      bind: function (me) {
        var f = this, a = slice.call(arguments, 1);
        function N() { }
        function b() { return f.apply(this instanceof N ? this : me, a.concat(slice.call(arguments))); }
        N.prototype = f.prototype;
        b.prototype = new N();
        return b;
      }
    });
    add(A, {
      find: function (f, me) { for (var i = 0; i < this.length; i++) if (f.call(me, this[i], i, this)) return this[i]; },
      findIndex: function (f, me) { for (var i = 0; i < this.length; i++) if (f.call(me, this[i], i, this)) return i; return -1; },
      findLast: function (f, me) { for (var i = this.length - 1; i >= 0; i--) if (f.call(me, this[i], i, this)) return this[i]; },
      findLastIndex: function (f, me) { for (var i = this.length - 1; i >= 0; i--) if (f.call(me, this[i], i, this)) return i; return -1; },
      includes: function (x, i) { for (i = from(i, this.length); i < this.length; i++) if (Object.is(this[i], x) || this[i] === x) return true; return false; },
      fill: function (x, a, b) { a = from(a, this.length); b = b === undefined ? this.length : from(b, this.length); for (; a < b; a++) this[a] = x; return this; },
      flat: function (n) { return flat(this, n === undefined ? 1 : n, []); },
      flatMap: function (f, me) { return flat(this.map(f, me), 1, []); },
      at: function (i) { i = int(i); return this[i < 0 ? this.length + i : i]; }
    });
    add(Array, {
      of: function () { return slice.call(arguments); },
      from: function (l, f, me) {
        var o = [], it, x, i;
        if (l === null || l === undefined) throw new TypeError('Array.from: no list');
        x = w.Symbol && w.Symbol.iterator; x = x && l[x] || l[SYM];
        if (typeof x === 'function' && !Array.isArray(l)) { it = x.call(l); while (!(x = it.next()).done) o.push(x.value); } else if (typeof l.next === 'function') while (!(x = l.next()).done) o.push(x.value);
        else for (i = 0; i < int(l.length); i++) o.push(typeof l === 'string' ? l.charAt(i) : l[i]);
        return f ? o.map(function (y, n) { return f.call(me, y, n); }) : o;
      }
    });
    add(String.prototype, {
      includes: function (s, i) { return this.indexOf(s, i) >= 0; },
      startsWith: function (s, i) { i = i || 0; return this.substr(i, String(s).length) === String(s); },
      endsWith: function (s, i) { var t = i === undefined ? String(this) : this.slice(0, i); s = String(s); return t.length >= s.length && t.slice(t.length - s.length) === s; },
      repeat: function (n) { var o = '', s = String(this); for (n = int(n); n > 0; n >>= 1) { if (n & 1) o += s; s += s; } return o; },
      padStart: function (n, f) { n = int(n) - this.length; f = f === undefined ? ' ' : String(f); return n > 0 && f ? f.repeat(Math.ceil(n / f.length)).slice(0, n) + this : String(this); },
      padEnd: function (n, f) { n = int(n) - this.length; f = f === undefined ? ' ' : String(f); return n > 0 && f ? this + f.repeat(Math.ceil(n / f.length)).slice(0, n) : String(this); },
      trimStart: function () { return this.replace(/^[\s\uFEFF\xA0]+/, ''); },
      trimEnd: function () { return this.replace(/[\s\uFEFF\xA0]+$/, ''); },
      at: function (i) { i = int(i); return this.charAt(i < 0 ? this.length + i : i) || undefined; },
      codePointAt: function (i) { var a = this.charCodeAt(i = int(i)), b = this.charCodeAt(i + 1); return a !== a ? undefined : a >= 0xD800 && a < 0xDC00 && b >= 0xDC00 && b < 0xE000 ? (a - 0xD800) * 1024 + b - 0xDC00 + 65536 : a; },
      normalize: function () { return String(this); },
      replaceAll: function (a, b) { return a instanceof RegExp ? this.replace(a, b) : typeof b === 'function' ? this.split(a).reduce(function (x, y) { return x + b(a) + y; }) : this.split(a).join(b); },
      matchAll: function (r) { var o = [], m, s = String(this); r = new RegExp(r.source, 'g' + (r.ignoreCase ? 'i' : '') + (r.multiline ? 'm' : '')); while ((m = r.exec(s))) { o.push(m); if (!m[0]) r.lastIndex++; } return iter(o, function (x) { return x; }); }
    });
    add(String, {
      raw: function (t) { var o = '', i; for (i = 0; i < t.raw.length; i++) o += t.raw[i] + (i + 1 < t.raw.length && i + 1 < arguments.length ? arguments[i + 1] : ''); return o; },
      fromCodePoint: function () { return slice.call(arguments).map(function (c) { c = Number(c); return c > 65535 ? String.fromCharCode(0xD800 + (c - 65536 >> 10), 0xDC00 + (c - 65536 & 1023)) : String.fromCharCode(c); }).join(''); }
    });
    add(Number, {
      isFinite: function (x) { return typeof x === 'number' && isFinite(x); }, isNaN: function (x) { return x !== x; },
      isInteger: function (x) { return typeof x === 'number' && isFinite(x) && Math.floor(x) === x; },
      isSafeInteger: function (x) { return Number.isInteger(x) && Math.abs(x) <= 9007199254740991; },
      parseFloat: parseFloat, parseInt: parseInt, EPSILON: Math.pow(2, -52), MAX_SAFE_INTEGER: 9007199254740991, MIN_SAFE_INTEGER: -9007199254740991
    });
    add(Math, {
      trunc: function (x) { return x < 0 ? Math.ceil(x) : Math.floor(x); }, sign: function (x) { x = +x; return x > 0 ? 1 : x < 0 ? -1 : x; },
      log2: function (x) { return Math.log(x) / Math.LN2; }, log10: function (x) { return Math.log(x) / Math.LN10; }, log1p: function (x) { return Math.abs(x) < 1e-5 ? x - x * x / 2 : Math.log(1 + x); },
      expm1: function (x) { return Math.abs(x) < 1e-5 ? x + x * x / 2 : Math.exp(x) - 1; }, cbrt: function (x) { return x < 0 ? -Math.pow(-x, 1 / 3) : Math.pow(x, 1 / 3); },
      sinh: function (x) { return (Math.exp(x) - Math.exp(-x)) / 2; }, cosh: function (x) { return (Math.exp(x) + Math.exp(-x)) / 2; }, tanh: function (x) { return x > 20 ? 1 : x < -20 ? -1 : (Math.exp(2 * x) - 1) / (Math.exp(2 * x) + 1); },
      hypot: function () { return Math.sqrt(slice.call(arguments).reduce(function (s, x) { return s + x * x; }, 0)); },
      clz32: function (x) { x = x >>> 0; return x ? 31 - Math.floor(Math.log(x + 0.5) / Math.LN2) : 32; }, fround: function (x) { return new Float32Array([x])[0]; },
      imul: function (a, b) { return (a & 65535) * (b & 65535) + ((a >>> 16) * (b & 65535) + (a & 65535) * (b >>> 16) << 16 >>> 0) | 0; }
    });
  });

  // ---- Symbol, Map, Set, WeakMap ---------------------------------------------------------------------------------------------------------
  function iter(list, f) {
    var i = 0, o = {next: function () { return i < list.length ? {value: f(list[i], i++), done: false} : {value: undefined, done: true}; }};
    hide(o, SYM, function () { return o; });
    return o;
  }
  group(function () {
    // No Symbol of ours: scripts for ES5 bring their own or do without, and two different ones in a page do not fit together (tried on real sites).
    // '@@iterator' is the name that such scripts look for when there is none.
    if (w.Symbol) SYM = w.Symbol.iterator;
    var set = {keys: function () { return iter(this, function (_x, i) { return i; }); }, entries: function () { return iter(this, function (x, i) { return [i, x]; }); }};
    set[SYM] = function () { return iter(this, function (x) { return x; }); };
    set.values = set[SYM];
    delete set.values;                                      // Array.prototype.values breaks old pages: real Safaris had to wait with it as well
    add(A, set);
    [w.NodeList, w.HTMLCollection, w.DOMTokenList].forEach(function (c) { var s = {}; s[SYM] = A[SYM]; if (c) add(c.prototype, s); });
    var str = {};
    str[SYM] = function () { return iter(String(this).match(/[\uD800-\uDBFF][\uDC00-\uDFFF]|[\s\S]/g) || [], function (x) { return x; }); };
    add(String.prototype, str);
  });
  group(function () {
    var ID = '__leo_id', next = 1;
    function key(x) {
      var t = typeof x;
      if (x === null || t !== 'object' && t !== 'function') return (t === 'number' ? x === 0 ? 'n0' : 'n' + x : t.charAt(0) + t.charAt(1) + x);
      if (!Object.prototype.hasOwnProperty.call(x, ID)) hide(x, ID, next++);
      return Object.prototype.hasOwnProperty.call(x, ID) ? 'o' + x[ID] : null;                 // null = sealed object, looked for one by one
    }
    function Base() { this._k = {}; this._l = []; this._n = 0; }
    function at(m, x) {
      var k = key(x), i;
      if (k !== null) return m._k.hasOwnProperty(k) ? m._k[k] : null;
      for (i = 0; i < m._l.length; i++) if (m._l[i] && m._l[i][0] === x) return m._l[i];
      return null;
    }
    var proto = {
      has: function (x) { return !!at(this, x); }, get: function (x) { var e = at(this, x); return e ? e[1] : undefined; },
      _put: function (x, v) {
        var e = at(this, x), k;
        if (e) e[1] = v; else { e = [x === 0 ? 0 : x, v]; this._l.push(e); this._n++; k = key(x); if (k !== null) this._k[k] = e; }
        return this;
      },
      'delete': function (x) {
        var e = at(this, x), k;
        if (!e) return false;
        this._l[this._l.indexOf(e)] = null;
        this._n--;
        k = key(x);
        if (k !== null) delete this._k[k];
        if (this._l.length > 32 && this._l.length > 3 * this._n && !this._w) this._l = this._l.filter(Boolean);
        return true;
      },
      clear: function () { for (var i = 0; i < this._l.length; i++) this._l[i] = null; this._l = this._w ? this._l : []; this._k = {}; this._n = 0; },
      forEach: function (f, me) { this._w = (this._w || 0) + 1; try { for (var i = 0; i < this._l.length; i++) if (this._l[i]) f.call(me, this._l[i][1], this._l[i][0], this); } finally { this._w--; } }
    };
    function live(m, f) {
      var l = m._l, i = 0, o = {next: function () { if (l !== m._l) { l = m._l; i = Math.min(i, l.length); } while (i < l.length && !l[i]) i++; return i < l.length ? {value: f(l[i++]), done: false} : {value: undefined, done: true}; }};
      hide(o, SYM, function () { return o; });
      return o;
    }
    function make(name, isSet, weak) {
      if (w[name]) return;
      var C = function (l) {
        if (!(this instanceof C)) throw new TypeError(name + ' needs new');
        ['_k', '_l', '_n', '_w'].forEach(function (k) { hide(this, k, undefined); }, this);
        Base.call(this);
        if (l !== null && l !== undefined) Array.from(l).forEach(function (x) { if (isSet) this.add(x); else this.set(x[0], x[1]); }, this);
      }, p = C.prototype, it = {};
      Object.keys(proto).forEach(function (k) { if (!weak || k !== 'forEach' && k !== 'clear') hide(p, k, proto[k]); });
      if (isSet) { hide(p, 'add', function (x) { return this._put(x, x); }); delete p.get; } else hide(p, 'set', proto._put);
      if (!weak) {
        getter(p, 'size', function () { return this._n; });
        it.values = function () { return live(this, function (e) { return e[1]; }); };
        it.keys = function () { return live(this, function (e) { return e[0]; }); };
        it.entries = function () { return live(this, function (e) { return [e[0], e[1]]; }); };
        it[SYM] = isSet ? it.values : it.entries;
        add(p, it);
      } else {                                              // the value hangs on the object itself, so nothing is kept alive
        var mark = '__leo_w' + next++, n = 0;
        C = function (l) { hide(this, '_id', mark + '_' + n++); if (l) Array.from(l).forEach(function (x) { if (isSet) this.add(x); else this.set(x[0], x[1]); }, this); };
        p = C.prototype;
        hide(p, 'has', function (x) { return !!x && Object.prototype.hasOwnProperty.call(x, this._id); });
        hide(p, 'delete', function (x) { return this.has(x) && delete x[this._id]; });
        hide(p, isSet ? 'add' : 'set', function (x, v) { if (x !== Object(x)) throw new TypeError('not an object'); hide(x, this._id, isSet ? true : v); return this; });
        if (!isSet) hide(p, 'get', function (x) { return this.has(x) ? x[this._id] : undefined; });
      }
      hide(p, 'constructor', C);
      hide(w, name, C);
    }
    make('Map', false);
    make('Set', true);
    make('WeakMap', false, true);
    make('WeakSet', true, true);
    if (!w.WeakRef) { hide(w, 'WeakRef', function (x) { this.x = x; }); hide(w.WeakRef.prototype, 'deref', function () { return this.x; }); }
  });

  // ---- Promise --------------------------------------------------------------------------------------------------------------------------
  var soon = (function () {
    var list = [], on = false, M = w.MutationObserver || w.WebKitMutationObserver, t, n = 0;
    function run() {
      var i, l;
      on = false;
      for (i = 0; i < 1000 && list.length; i++) { l = list; list = []; l.forEach(function (f) { try { f(); } catch (e) { w.setTimeout(function () { throw e; }, 0); } }); }
      if (list.length) go();
    }
    function go() { on = true; if (t) t.data = String(n = 1 - n); else w.setTimeout(run, 0); }
    if (M && d.createTextNode) { t = d.createTextNode('0'); new M(run).observe(t, {characterData: true}); hide(w, '__leoKeep', t); }
    return function (f) { list.push(f); if (!on) go(); };
  }());
  group(function () {
    add(w, {queueMicrotask: soon});
    var P = w.Promise;
    if (!P) {
      P = function (f) {
        if (!(this instanceof P)) throw new TypeError('Promise needs new');
        var me = this;
        hide(me, '_s', 0); hide(me, '_v', undefined); hide(me, '_l', []);
        run(f, function (v) { settle(me, v); }, function (e) { end(me, 2, e); });
      };
      var run = function (f, ok, no) {
        var done = false;
        try { f(function (v) { if (!done) { done = true; ok(v); } }, function (e) { if (!done) { done = true; no(e); } }); } catch (e) { if (!done) { done = true; no(e); } }
      }, end = function (p, s, v) {
        if (p._s) return;
        p._s = s; p._v = v;
        p._l.forEach(function (x) { react(p, x); });
        p._l = [];
      }, settle = function (p, v) {
        var then;
        if (v === p) return end(p, 2, new TypeError('a promise cannot wait for itself'));
        try { then = v && (typeof v === 'object' || typeof v === 'function') && v.then; } catch (e) { return end(p, 2, e); }
        if (typeof then !== 'function') return end(p, 1, v);
        soon(function () { run(function (a, b) { then.call(v, a, b); }, function (x) { settle(p, x); }, function (e) { end(p, 2, e); }); });
      }, react = function (p, x) {
        soon(function () {
          var f = x[p._s - 1], v;
          if (typeof f !== 'function') { if (p._s === 1) x[2](p._v); else x[3](p._v); return; }
          try { v = f(p._v); } catch (e) { x[3](e); return; }
          x[2](v);
        });
      };
      hide(P.prototype, 'then', function (a, b) {
        var p = this, C = p.constructor === P || !p.constructor ? P : p.constructor;
        return new C(function (ok, no) { var x = [a, b, ok, no]; if (p._s) react(p, x); else p._l.push(x); });
      });
      hide(P.prototype, 'constructor', P);
      hide(P.prototype, 'catch', function (b) { return this.then(undefined, b); });
      hide(P, 'resolve', function (v) { return v instanceof P ? v : new P(function (ok) { ok(v); }); });
      hide(P, 'reject', function (e) { return new P(function (_ok, no) { no(e); }); });
      hide(P, 'all', function (l) {
        return new P(function (ok, no) {
          var o = [], n;
          l = Array.from(l); n = l.length;
          if (!n) ok(o);
          l.forEach(function (x, i) { P.resolve(x).then(function (v) { o[i] = v; if (!--n) ok(o); }, no); });
        });
      });
      hide(P, 'race', function (l) { return new P(function (ok, no) { Array.from(l).forEach(function (x) { P.resolve(x).then(ok, no); }); }); });
      hide(w, 'Promise', P);
    }
    add(P.prototype, {'finally': function (f) { return this.then(function (v) { return P.resolve(f && f()).then(function () { return v; }); }, function (e) { return P.resolve(f && f()).then(function () { throw e; }); }); }});
    add(P, {
      allSettled: function (l) { return P.all(Array.from(l).map(function (x) { return P.resolve(x).then(function (v) { return {status: 'fulfilled', value: v}; }, function (e) { return {status: 'rejected', reason: e}; }); })); },
      any: function (l) { return new P(function (ok, no) { l = Array.from(l); var e = [], n = l.length; if (!n) no(new Error('no promise')); l.forEach(function (x, i) { P.resolve(x).then(ok, function (y) { e[i] = y; if (!--n) { var z = new Error('all failed'); z.errors = e; no(z); } }); }); }); },
      withResolvers: function () { var o = {}; o.promise = new P(function (a, b) { o.resolve = a; o.reject = b; }); return o; }
    });
  });

  // ---- events and elements ---------------------------------------------------------------------------------------------------------------
  group(function () {
    // {passive: true} as third word means "capture" to an old browser: read it as it is meant
    [w, w.Node && w.Node.prototype, w.XMLHttpRequest && w.XMLHttpRequest.prototype].forEach(function (o) {
      if (!o || !o.addEventListener) return;
      var on = o.addEventListener, off = o.removeEventListener;
      hide(o, 'addEventListener', function (t, f, x) {
        var me = this || w, g = f;
        if (x && typeof x === 'object') {
          if (x.signal && x.signal.aborted) return;
          if (x.once && f) {
            g = f.__leoOnce = f.__leoOnce || function (e) { off.call(this, e.type, g, false); off.call(this, e.type, g, true); return typeof f === 'function' ? f.call(this, e) : f.handleEvent(e); };
          }
          if (x.signal) x.signal.addEventListener('abort', function () { off.call(me, t, g, !!x.capture); });
          x = !!x.capture;
        }
        return on.call(me, t, g, !!x);
      });
      hide(o, 'removeEventListener', function (t, f, x) {
        x = !!(x && typeof x === 'object' ? x.capture : x);
        if (f && f.__leoOnce) off.call(this || w, t, f.__leoOnce, x);
        return off.call(this || w, t, f, x);
      });
    });
    function maker(name, kind, init) {
      try { new w[name]('x'); return; } catch (e) { }
      var old = w[name], C = function (type, o) {
        var e = d.createEvent(kind);
        o = o || {};
        init(e, String(type), !!o.bubbles, !!o.cancelable, o);
        return e;
      };
      if (old) C.prototype = old.prototype;
      hide(w, name, C);
    }
    maker('Event', 'Event', function (e, t, b, c) { e.initEvent(t, b, c); });
    maker('CustomEvent', 'CustomEvent', function (e, t, b, c, o) { e.initCustomEvent(t, b, c, o.detail === undefined ? null : o.detail); });
    maker('MouseEvent', 'MouseEvents', function (e, t, b, c, o) { e.initMouseEvent(t, b, c, w, o.detail || 0, o.screenX || 0, o.screenY || 0, o.clientX || 0, o.clientY || 0, !!o.ctrlKey, !!o.altKey, !!o.shiftKey, !!o.metaKey, o.button || 0, null); });
  });
  group(function () {
    var E = w.Element && w.Element.prototype, N = w.Node && w.Node.prototype;
    if (!E) return;
    function nodes(l) {
      var f = d.createDocumentFragment();
      slice.call(l).forEach(function (x) { f.appendChild(x && x.nodeType ? x : d.createTextNode(String(x))); });
      return f;
    }
    var child = {
      remove: function () { if (this.parentNode) this.parentNode.removeChild(this); },
      before: function () { if (this.parentNode) this.parentNode.insertBefore(nodes(arguments), this); },
      after: function () { var n = this.nextSibling, p = this.parentNode; if (p) p.insertBefore(nodes(arguments), n); },
      replaceWith: function () { if (this.parentNode) this.parentNode.replaceChild(nodes(arguments), this); }
    }, parent = {
      append: function () { this.appendChild(nodes(arguments)); }, prepend: function () { this.insertBefore(nodes(arguments), this.firstChild); },
      replaceChildren: function () { while (this.firstChild) this.removeChild(this.firstChild); this.appendChild(nodes(arguments)); }
    };
    add(E, child); add(w.CharacterData && w.CharacterData.prototype, child);
    [E, w.Document && w.Document.prototype, w.DocumentFragment && w.DocumentFragment.prototype].forEach(function (p) {
      add(p, parent);
      getter(p, 'children', function () { return A.filter.call(this.childNodes, function (x) { return x.nodeType === 1; }); });
      getter(p, 'firstElementChild', function () { return this.children[0] || null; });
      getter(p, 'lastElementChild', function () { return this.children[this.children.length - 1] || null; });
      getter(p, 'childElementCount', function () { return this.children.length; });
    });
    add(E, {matches: E.webkitMatchesSelector});
    add(E, {
      closest: function (s) { for (var e = this; e && e.nodeType === 1; e = e.parentNode) if (e.matches(s)) return e; return null; },
      toggleAttribute: function (k, on) { var h = this.hasAttribute(k); if (on === undefined) on = !h; if (on && !h) this.setAttribute(k, ''); if (!on && h) this.removeAttribute(k); return !!on; },
      getAttributeNames: function () { return A.map.call(this.attributes, function (a) { return a.name; }); },
      insertAdjacentElement: function (at, e) {
        var p = this.parentNode;
        at = at.toLowerCase();
        if (at === 'beforebegin') p.insertBefore(e, this); else if (at === 'afterbegin') this.insertBefore(e, this.firstChild); else if (at === 'beforeend') this.appendChild(e); else p.insertBefore(e, this.nextSibling);
        return e;
      }
    });
    getter(N, 'isConnected', function () { return (this.ownerDocument || this).contains ? d.documentElement.contains(this) || this === d : false; });
    add(N, {getRootNode: function () { for (var e = this; e.parentNode;) e = e.parentNode; return e; }});
    [w.NodeList, w.DOMTokenList].forEach(function (c) { add(c && c.prototype, {forEach: A.forEach}); });
    getter(w.Document && w.Document.prototype, 'scrollingElement', function () { return this.body; });
    var L = w.DOMTokenList && w.DOMTokenList.prototype, t = d.createElement('i');
    if (L && t.classList) {
      t.classList.add('a', 'b');
      if (!t.classList.contains('b')) ['add', 'remove'].forEach(function (k) { var f = L[k]; hide(L, k, function () { for (var i = 0; i < arguments.length; i++) f.call(this, arguments[i]); }); });
      t.classList.toggle('c', false);
      if (t.classList.contains('c')) hide(L, 'toggle', function (c, on) { if (on === undefined) on = !this.contains(c); this[on ? 'add' : 'remove'](c); return !!on; });
      add(L, {replace: function (a, b) { if (!this.contains(a)) return false; this.remove(a); this.add(b); return true; }});
    }
    if (!('content' in d.createElement('template'))) getter(w.HTMLElement && w.HTMLElement.prototype, 'content', function () {
      if (this.nodeName !== 'TEMPLATE') return undefined;
      if (!this.__leoFrag) { hide(this, '__leoFrag', d.createDocumentFragment()); while (this.firstChild) this.__leoFrag.appendChild(this.firstChild); }
      return this.__leoFrag;
    });
    // scrollTo({top: ...})
    ['scrollTo', 'scrollBy', 'scroll'].forEach(function (k) {
      var f = w[k];
      if (f) hide(w, k, function (x, y) { if (x && typeof x === 'object') { y = x.top === undefined ? k === 'scrollBy' ? 0 : w.pageYOffset : x.top; x = x.left === undefined ? k === 'scrollBy' ? 0 : w.pageXOffset : x.left; } return f.call(w, x || 0, y || 0); });
      if (k !== 'scroll') { var s = {}; s[k] = function (x, y) { if (x && typeof x === 'object') { y = x.top; x = x.left; } var by = k === 'scrollBy'; if (x !== undefined) this.scrollLeft = by ? this.scrollLeft + x : x; if (y !== undefined) this.scrollTop = by ? this.scrollTop + y : y; }; add(E, s); }
    });
  });

  // ---- timing and watching -----------------------------------------------------------------------------------------------------------------
  group(function () {
    var t0 = Date.now();
    if (!w.performance) hide(w, 'performance', {});
    var none = function () { return []; }, nil = function () { };
    add(w.performance, {now: function () { return Date.now() - t0; }, mark: nil, measure: nil, clearMarks: nil, clearMeasures: nil, getEntriesByType: none, getEntriesByName: none, getEntries: none, timeOrigin: t0});
    add(w, {
      requestAnimationFrame: w.webkitRequestAnimationFrame || function (f) { return w.setTimeout(function () { f(w.performance.now()); }, 16); },
      cancelAnimationFrame: w.webkitCancelAnimationFrame || w.webkitCancelRequestAnimationFrame || function (i) { w.clearTimeout(i); },
      requestIdleCallback: function (f) { return w.setTimeout(function () { var s = Date.now(); f({didTimeout: false, timeRemaining: function () { return Math.max(0, 40 - (Date.now() - s)); }}); }, 60); },
      cancelIdleCallback: function (i) { w.clearTimeout(i); }
    });
    if (!w.MutationObserver && w.WebKitMutationObserver) hide(w, 'MutationObserver', w.WebKitMutationObserver);
    if (w.matchMedia) {
      var q = w.matchMedia('all');
      if (q && !q.addEventListener) add(Object.getPrototypeOf(q), {addEventListener: function (_t, f) { this.addListener(f); }, removeEventListener: function (_t, f) { this.removeListener(f); }});
    }
    // IntersectionObserver and ResizeObserver: looked at after scrolling, turning and every new part of the page
    var all = [], wait = 0;
    function check() { wait = 0; all.slice().forEach(function (o) { o._look(); }); }
    function later() { if (!wait && all.length) wait = w.setTimeout(check, 120); }
    ['scroll', 'resize', 'load', 'touchend', 'orientationchange'].forEach(function (t) { w.addEventListener(t, later, true); });
    if (w.MutationObserver) group(function () { new w.MutationObserver(later).observe(d, {childList: true, subtree: true}); });
    function watcher(look) {
      var C = function (f, o) { this._f = f; this._o = o || {}; this._l = []; this.root = this._o.root || null; this.thresholds = [].concat(this._o.threshold || 0); };
      C.prototype = {
        observe: function (e) { if (!this._l.some(function (x) { return x.e === e; })) { this._l.push({e: e}); if (all.indexOf(this) < 0) all.push(this); later(); } },
        unobserve: function (e) { this._l = this._l.filter(function (x) { return x.e !== e; }); },
        disconnect: function () { var i = all.indexOf(this); this._l = []; if (i >= 0) all.splice(i, 1); },
        takeRecords: function () { return []; },
        _look: function () {
          var me = this, out = [];
          me._l.forEach(function (x) { var r = look.call(me, x); if (r) out.push(r); });
          if (out.length) try { me._f(out, me); } catch (e) { w.setTimeout(function () { throw e; }, 0); }
        }
      };
      return C;
    }
    if (!w.IntersectionObserver) {
      hide(w, 'IntersectionObserver', watcher(function (x) {
        var r = x.e.getBoundingClientRect(), box = this.root && this.root.getBoundingClientRect ? this.root.getBoundingClientRect() : {left: 0, top: 0, right: w.innerWidth, bottom: w.innerHeight}, m = String(this._o.rootMargin || '0px').split(/\s+/), size = [w.innerHeight, w.innerWidth];
        function side(i) { var v = m[i] || m[i - 2] || m[0]; return /%/.test(v) ? parseFloat(v) * size[i % 2] / 100 : parseFloat(v) || 0; }
        var a = Math.min(r.right, box.right + side(1)) - Math.max(r.left, box.left - side(3)), b = Math.min(r.bottom, box.bottom + side(2)) - Math.max(r.top, box.top - side(0));
        var shown = a >= 0 && b >= 0 && (r.width || r.height || x.e.offsetParent), area = r.width * r.height, part = !shown ? 0 : area ? Math.min(1, a * b / area) : 1;
        var step = shown ? this.thresholds.filter(function (t) { return part >= t; }).length || 0.5 : 0;
        if (step === x.was) return null;
        x.was = step;
        return {target: x.e, isIntersecting: step >= 1, intersectionRatio: part, boundingClientRect: r, intersectionRect: r, rootBounds: null, time: w.performance.now()};
      }));
      hide(w, 'IntersectionObserverEntry', function () { });
      hide(w.IntersectionObserverEntry.prototype, 'intersectionRatio', 0);
      hide(w.IntersectionObserverEntry.prototype, 'isIntersecting', false);
    }
    if (!w.ResizeObserver) hide(w, 'ResizeObserver', watcher(function (x) {
      var a = x.e.clientWidth || x.e.offsetWidth || 0, b = x.e.clientHeight || x.e.offsetHeight || 0;
      if (a === x.a && b === x.b) return null;
      x.a = a; x.b = b;
      return {target: x.e, contentRect: {x: 0, y: 0, left: 0, top: 0, right: a, bottom: b, width: a, height: b}, contentBoxSize: [{inlineSize: a, blockSize: b}], borderBoxSize: [{inlineSize: a, blockSize: b}]};
    }));
  });

  // ---- addresses, fetch ----------------------------------------------------------------------------------------------------------------------
  group(function () {
    function dec(s) { try { return decodeURIComponent(s.replace(/\+/g, ' ')); } catch (e) { return s; } }
    function enc(s) { return encodeURIComponent(s).replace(/%20/g, '+').replace(/[!'()~]/g, function (c) { return '%' + c.charCodeAt(0).toString(16).toUpperCase(); }); }
    if (!w.URLSearchParams) {
      var Q = function (q) {
        var l = [];
        hide(this, '_l', l);
        if (typeof q === 'string') q.replace(/^\?/, '').split('&').forEach(function (x) { if (x) { var i = x.indexOf('='); l.push(i < 0 ? [dec(x), ''] : [dec(x.slice(0, i)), dec(x.slice(i + 1))]); } });
        else if (q instanceof Q || Array.isArray(q)) Array.from(q).forEach(function (x) { l.push([String(x[0]), String(x[1])]); });
        else if (q) Object.keys(q).forEach(function (k) { l.push([k, String(q[k])]); });
      }, set = {
        get: function (k) { var x = this._l.filter(function (e) { return e[0] === k; })[0]; return x ? x[1] : null; },
        getAll: function (k) { return this._l.filter(function (e) { return e[0] === k; }).map(function (e) { return e[1]; }); },
        has: function (k) { return this.get(k) !== null; },
        append: function (k, v) { this._l.push([String(k), String(v)]); this._on(); },
        'delete': function (k) { for (var i = this._l.length; i--;) if (this._l[i][0] === k) this._l.splice(i, 1); this._on(); },
        set: function (k, v) { var x = this._l.filter(function (e) { return e[0] === k; }), l = this._l; if (!x.length) return this.append(k, v); x[0][1] = String(v); x.slice(1).forEach(function (e) { l.splice(l.indexOf(e), 1); }); this._on(); },
        sort: function () { this._l.sort(function (a, b) { return a[0] < b[0] ? -1 : a[0] > b[0] ? 1 : 0; }); this._on(); },
        forEach: function (f, me) { this._l.forEach(function (e) { f.call(me, e[1], e[0], this); }, this); },
        keys: function () { return iter(this._l, function (e) { return e[0]; }); }, values: function () { return iter(this._l, function (e) { return e[1]; }); },
        entries: function () { return iter(this._l, function (e) { return [e[0], e[1]]; }); },
        _on: function () { }
      };
      set[SYM] = set.entries;
      add(Q.prototype, set);
      hide(Q.prototype, 'toString', function () { return this._l.map(function (e) { return enc(e[0]) + '=' + enc(e[1]); }).join('&'); });
      hide(w, 'URLSearchParams', Q);
    }
    var ok = false, old = w.URL || w.webkitURL;
    try { ok = new w.URL('b', 'http://a.b/c').href === 'http://a.b/b'; } catch (e) { }
    if (!ok) {
      var U = function (u, base) {
        var doc, a, b, me = this, q;
        u = String(u);
        if (!/^[a-z][a-z\d+.-]*:/i.test(u)) {
          if (base === undefined || !/^[a-z][a-z\d+.-]*:/i.test(String(base))) throw new TypeError('Invalid URL');
          doc = d.implementation.createHTMLDocument('');
          b = doc.createElement('base'); b.href = String(base); doc.head.appendChild(b);
        }
        a = (doc || d).createElement('a');
        if (doc) doc.body.appendChild(a);
        a.href = u;
        a.href = a.href;                                    // eslint-disable-line no-self-assign
        if (!a.href || a.protocol === ':' || /^https?:$/.test(a.protocol) && !a.hostname) throw new TypeError('Invalid URL');
        hide(me, '_a', a);
        q = new w.URLSearchParams(a.search);
        hide(q, '_on', function () { var s = q.toString(); a.search = s ? '?' + s : ''; });
        hide(me, 'searchParams', q);
      };
      ['href', 'protocol', 'host', 'hostname', 'port', 'pathname', 'search', 'hash'].forEach(function (k) {
        Object.defineProperty(U.prototype, k, {configurable: true, enumerable: true, get: function () {
          var v = this._a[k];
          return k === 'pathname' ? v.charAt(0) === '/' || !/^(?:https?|ftp|file):$/.test(this._a.protocol) ? v : '/' + v : k === 'host' ? v.replace(this._a.protocol === 'https:' ? /:443$/ : /:80$/, '') : k === 'port' ? v === '0' || v === (this._a.protocol === 'https:' ? '443' : '80') ? '' : v : v;
        }, set: function (v) {
          this._a[k] = v;
          if (k === 'search' || k === 'href') { this.searchParams._l.length = 0; A.push.apply(this.searchParams._l, new w.URLSearchParams(this._a.search)._l); }
        }});
      });
      getter(U.prototype, 'origin', function () { return /^https?:$/.test(this.protocol) ? this.protocol + '//' + this.host : 'null'; });
      getter(U.prototype, 'username', function () { return ''; });
      getter(U.prototype, 'password', function () { return ''; });
      hide(U.prototype, 'toString', function () { return this.href; });
      hide(U.prototype, 'toJSON', function () { return this.href; });
      if (old) ['createObjectURL', 'revokeObjectURL'].forEach(function (k) { if (old[k]) hide(U, k, function (x) { return old[k](x); }); });
      hide(U, 'canParse', function (u, b) { try { return !!new U(u, b); } catch (e) { return false; } });
      hide(w, 'URL', U);
    }
    if (!w.location.origin) try { w.location.origin = w.location.protocol + '//' + w.location.host; } catch (e) { }
  });
  group(function () {
    if (!w.AbortController) {
      var T = function () { this.aborted = false; this.onabort = null; hide(this, '_l', []); };
      add(T.prototype, {addEventListener: function (_t, f) { this._l.push(f); }, removeEventListener: function (_t, f) { this._l = this._l.filter(function (x) { return x !== f; }); }, dispatchEvent: function () { return true; }, throwIfAborted: function () { if (this.aborted) throw this.reason; }});
      hide(w, 'AbortSignal', T);
      hide(w, 'AbortController', function () { this.signal = new T(); });
      hide(w.AbortController.prototype, 'abort', function (why) {
        var s = this.signal, e = why;
        if (s.aborted) return;
        if (e === undefined) { e = new Error('The operation was aborted.'); e.name = 'AbortError'; }
        s.aborted = true; s.reason = e;
        if (typeof s.onabort === 'function') s.onabort({type: 'abort', target: s});
        s._l.slice().forEach(function (f) { f.call(s, {type: 'abort', target: s}); });
      });
    }
    if (!w.TextEncoder) { hide(w, 'TextEncoder', function () { this.encoding = 'utf-8'; }); hide(w.TextEncoder.prototype, 'encode', function (s) { s = unescape(encodeURIComponent(s === undefined ? '' : s)); var a = new Uint8Array(s.length), i; for (i = 0; i < s.length; i++) a[i] = s.charCodeAt(i); return a; }); }
    if (!w.TextDecoder) {
      hide(w, 'TextDecoder', function () { this.encoding = 'utf-8'; });
      hide(w.TextDecoder.prototype, 'decode', function (b) { var a = !b ? [] : b.buffer ? new Uint8Array(b.buffer, b.byteOffset, b.byteLength) : new Uint8Array(b), s = '', i; for (i = 0; i < a.length; i++) s += String.fromCharCode(a[i]); try { return decodeURIComponent(escape(s)); } catch (e) { return s; } });
    }
    if (w.fetch || !w.XMLHttpRequest) return;
    var H = function (h) {
      hide(this, '_m', {});
      if (h instanceof H) h.forEach(function (v, k) { this.append(k, v); }, this);
      else if (Array.isArray(h)) h.forEach(function (x) { this.append(x[0], x[1]); }, this);
      else if (h) Object.keys(h).forEach(function (k) { this.append(k, h[k]); }, this);
    }, hs = {
      append: function (k, v) { k = String(k).toLowerCase(); this._m[k] = this.has(k) ? this._m[k] + ', ' + v : String(v); },
      set: function (k, v) { this._m[String(k).toLowerCase()] = String(v); }, get: function (k) { k = String(k).toLowerCase(); return this.has(k) ? this._m[k] : null; },
      has: function (k) { return Object.prototype.hasOwnProperty.call(this._m, String(k).toLowerCase()); }, 'delete': function (k) { delete this._m[String(k).toLowerCase()]; },
      forEach: function (f, me) { Object.keys(this._m).forEach(function (k) { f.call(me, this._m[k], k, this); }, this); },
      keys: function () { return iter(Object.keys(this._m), function (k) { return k; }); }, entries: function () { var m = this._m; return iter(Object.keys(m), function (k) { return [k, m[k]]; }); },
      values: function () { var m = this._m; return iter(Object.keys(m), function (k) { return m[k]; }); }
    };
    hs[SYM] = hs.entries;
    add(H.prototype, hs);
    function body(o) {
      function once(f) { return function () { if (this.bodyUsed) return w.Promise.reject(new TypeError('body already read')); this.bodyUsed = true; try { return w.Promise.resolve(f.call(this, this._b)); } catch (e) { return w.Promise.reject(e); } }; }
      function str(b) { return b instanceof ArrayBuffer ? new w.TextDecoder().decode(b) : b === null || b === undefined ? '' : String(b); }
      add(o, {
        text: once(str), json: once(function (b) { return JSON.parse(str(b)); }),
        arrayBuffer: once(function (b) { return b instanceof ArrayBuffer ? b : new w.TextEncoder().encode(str(b)).buffer; }),
        blob: once(function (b) { var B = w.WebKitBlobBuilder || w.BlobBuilder, x, t = this.headers.get('content-type') || ''; try { return new w.Blob([b === null ? '' : b], {type: t}); } catch (e) { x = new B(); x.append(b); return x.getBlob(t); } })
      });
    }
    var R = function (b, o) {
      o = o || {};
      hide(this, '_b', b === undefined ? null : b);
      this.bodyUsed = false; this.type = 'default'; this.status = o.status === undefined ? 200 : o.status; this.ok = this.status > 199 && this.status < 300;
      this.statusText = o.statusText || ''; this.headers = new H(o.headers); this.url = o.url || ''; this.redirected = false;
    }, Rq = function (u, o) {
      var r = u instanceof Rq ? u : null;
      o = o || {};
      this.url = r ? r.url : String(u); this.method = String(o.method || r && r.method || 'GET').toUpperCase(); this.headers = new H(o.headers || r && r.headers);
      this.credentials = o.credentials || r && r.credentials || 'same-origin'; this.signal = o.signal || r && r.signal || null; this.mode = o.mode || r && r.mode || 'cors'; this.bodyUsed = false;
      hide(this, '_b', o.body !== undefined ? o.body : r ? r._b : null);
    };
    body(R.prototype); body(Rq.prototype);
    add(R.prototype, {clone: function () { return new R(this._b, {status: this.status, statusText: this.statusText, headers: this.headers, url: this.url}); }});
    add(R, {error: function () { return new R(null, {status: 0}); }, json: function (x, o) { return new R(JSON.stringify(x), o); }});
    add(Rq.prototype, {clone: function () { return new Rq(this); }});
    hide(w, 'Headers', H); hide(w, 'Response', R); hide(w, 'Request', Rq);
    hide(w, 'fetch', function (u, o) {
      return new w.Promise(function (ok, no) {
        var q = new Rq(u, o), x = new w.XMLHttpRequest(), s = q.signal, type = q._b;
        function stop() { x.abort(); no(s.reason || new Error('aborted')); }
        if (s && s.aborted) { no(s.reason); return; }
        x.onload = function () {
          var h = new H(), st = x.status || 200;
          (x.getAllResponseHeaders() || '').split(/\r?\n/).forEach(function (l) { var i = l.indexOf(':'); if (i > 0) h.append(l.slice(0, i).trim(), l.slice(i + 1).trim()); });
          ok(new R(x.response === undefined ? x.responseText : x.response, {status: st, statusText: x.statusText, headers: h, url: q.url}));
        };
        x.onerror = x.ontimeout = function () { no(new TypeError('Load failed')); };
        x.open(q.method, q.url, true);
        x.withCredentials = q.credentials === 'include';
        try { x.responseType = 'arraybuffer'; } catch (e) { }
        if (type instanceof w.URLSearchParams) { type = type.toString(); if (!q.headers.has('content-type')) q.headers.set('Content-Type', 'application/x-www-form-urlencoded;charset=UTF-8'); }
        q.headers.forEach(function (v, k) { try { x.setRequestHeader(k, v); } catch (e) { } });
        if (s) s.addEventListener('abort', stop);
        x.send(type === null || type === undefined ? null : type);
      });
    });
  });
}(window, document));
