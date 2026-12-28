// css.js   today's style sheets in the words of Safari 6 (WebKit 536.26): text in, text out. ES5 only. Also runs in node for the tests.
// var(--x) is worked out, flex becomes the old -webkit-box, grid becomes ordinary blocks, @layer / nesting / @supports are unfolded.
var leoCss = (function () {
  'use strict';
  var NEED = /var\(|\bflex\b|\bgrid\b|@layer|@supports|:is\(|:where\(|(?:min|max|clamp|calc|env)\(|gradient\(|sticky|(?:^|[;{\s])(?:transform|transition|animation|filter|appearance|user-select)\s*:|@keyframes|\binset|-inline|-block\b|\d[sdl]v[hw]\b|#(?:[\da-f]{8}|[\da-f]{4})\b|okl|rgba?\(\s*[\d.]+%?\s+\d|fit-content|&/i;
  var PRE = /^(?:transform(?:-origin|-style)?|transition(?:-\w+)*|animation(?:-\w+)*|perspective(?:-origin)?|backface-visibility|filter|user-select|appearance|column-(?:count|gap|width|rule)|columns|hyphens|text-size-adjust|tap-highlight-color|line-clamp|box-decoration-break|mask(?:-\w+)*)$/;
  var PACK = {'flex-start': 'start', start: 'start', left: 'start', normal: 'start', 'flex-end': 'end', end: 'end', right: 'end', center: 'center', 'space-between': 'justify', 'space-around': 'justify', 'space-evenly': 'justify'};
  var ALIGN = {'flex-start': 'start', start: 'start', 'flex-end': 'end', end: 'end', center: 'center', baseline: 'baseline', stretch: 'stretch', normal: 'stretch'};
  var SIDE = {'inline-start': 'left', 'inline-end': 'right', 'block-start': 'top', 'block-end': 'bottom'};
  var INHERITS = /^(?:color|font|line-height|letter-|text-(?:align|indent|transform)|visibility|white-space|word-|list-style|cursor|direction)/;
  // selectors that Safari 6 cannot read: one of them makes the whole line worthless, so it is taken out of the list
  var BADSEL = /:(?:focus-visible|focus-within|has|host|slotted|popover-open|modal|user-|autofill|open\b|state\(|dir\(|playing|paused|fullscreen|placeholder-shown|defined)|::(?:marker|backdrop|part|slotted|placeholder|file-selector|view-transition|cue|target-text|details-content|-moz|-ms)|:-moz|:-ms/;
  var vars = {}, some = {}, boxes = [];

  function size() {
    return typeof window !== 'undefined' && window.innerWidth ? [window.innerWidth, window.innerHeight] : [320, 416];
  }

  // ---- splitting -----------------------------------------------------------------------------------------------------------------------
  function close(t, i) {                                    // t[i] is "(": the place of its ")"
    var n = 0, c, q;
    for (; i < t.length; i++) {
      c = t.charAt(i);
      if (q) { if (c === '\\') i++; else if (c === q) q = ''; } else if (c === '"' || c === "'") q = c;
      else if (c === '(') n++;
      else if (c === ')' && !--n) return i;
    }
    return -1;
  }

  function split(t, by) {                                   // at the top level only
    var out = [], n = 0, from = 0, q = '', c, i;
    if (t.indexOf(by) < 0) return [t.trim()];
    for (i = 0; i < t.length; i++) {
      c = t.charAt(i);
      if (c === '\\') { i++; continue; }
      if (q) { if (c === q) q = ''; } else if (c === '"' || c === "'") q = c;
      else if (c === '(' || c === '[') n++;
      else if (c === ')' || c === ']') n--;
      else if (!n && (by === ' ' ? /\s/.test(c) : c === by)) { if (by !== ' ' || i > from) out.push(t.slice(from, i).trim()); from = i + 1; }
    }
    if (by !== ' ' || from < t.length) out.push(t.slice(from).trim());
    return out;
  }

  // a tree: {h: head, k: [children]} or {d: declaration or @statement}
  function parse(t) {
    var stop = /["'(){};\\]|\/\*/g, root = {h: '', k: []}, stack = [root], from = 0, part = '', m, i, at, s;
    function put(end) {
      var s = (part + t.slice(from, end)).trim();
      part = '';
      return s;
    }
    while ((m = stop.exec(t))) {
      i = m.index;
      at = stack[stack.length - 1];
      if (m[0] === '/*') {
        part += t.slice(from, i) + ' ';
        i = t.indexOf('*/', i + 2);
        if (i < 0) { from = t.length; break; }
        stop.lastIndex = from = i + 2;
      } else if (m[0] === '\\') stop.lastIndex = i + 2;
      else if (m[0] === '"' || m[0] === "'") {
        for (i++; i < t.length && t.charAt(i) !== m[0] && t.charAt(i) !== '\n'; i++) if (t.charAt(i) === '\\') i++;
        stop.lastIndex = i + 1;
      } else if (m[0] === '(') {
        s = close(t, i);
        if (s > 0) stop.lastIndex = s + 1;
      } else if (m[0] === ')') continue;
      else {
        s = put(i);
        from = i + 1;
        if (m[0] === '{') {
          s = {h: s, k: []};
          at.k.push(s);
          stack.push(s);
        } else {
          if (s) at.k.push({d: s});
          if (m[0] === '}' && stack.length > 1) stack.pop();
        }
      }
    }
    s = put(t.length);
    if (s) stack[stack.length - 1].k.push({d: s});
    return root;
  }

  // ---- values --------------------------------------------------------------------------------------------------------------------------
  function each(v, name, f) {                               // every name( ... ) through f; f gives null = the declaration is worthless
    var i = 0, e, r, p;
    while ((i = v.indexOf(name + '(', i)) >= 0) {
      if (i && /[\w-]/.test(v.charAt(i - 1))) { i += name.length; continue; }
      p = i + name.length;
      e = close(v, p);
      if (e < 0) return null;
      r = f(v.slice(p + 1, e));
      if (r === null) return null;
      if (/[\w.#-]/.test(v.charAt(e + 1)) && /[\w%)]$/.test(r)) r += ' ';
      v = v.slice(0, i) + r + v.slice(e + 1);
      i += r.length;
    }
    return v;
  }

  function subst(v, own, depth) {
    if (v.indexOf('var(') < 0) return v;
    if (depth > 12) return null;
    return each(v, 'var', function (a) {
      var c = split(a, ','), name = c[0], x = own && own.hasOwnProperty(name) ? own[name] : vars.hasOwnProperty(name) ? vars[name] : null, r = null;
      if (x !== null) r = subst(x, x === (own && own[name]) ? null : own, depth + 1);
      if (r === null && c.length > 1) r = subst(a.slice(a.indexOf(',') + 1).trim(), own, depth + 1);
      if (r === null && x === null && some.hasOwnProperty(name)) r = subst(some[name], own, depth + 1);
      return r;
    });
  }

  function sum(t) {                                         // a length worked out in px, or NaN when it hangs on something else (%)
    var w = size(), list = t.replace(/calc\(/g, '(').match(/[\d.]+(?:e-?\d+)?[a-z%]*|[-+*\/()]|\S/gi) || [], i = 0;
    var UNIT = {'': 1, px: 1, rem: 16, em: 16, vw: w[0] / 100, vh: w[1] / 100, svh: w[1] / 100, dvh: w[1] / 100, lvh: w[1] / 100, pt: 4 / 3, ch: 8, ex: 8, vmin: Math.min(w[0], w[1]) / 100, vmax: Math.max(w[0], w[1]) / 100};
    function atom() {
      var x = list[i++], m, r;
      if (x === '-') return -atom();
      if (x === '+') return atom();
      if (x === '(') { r = add(); return list[i++] === ')' ? r : NaN; }
      m = /^([\d.]+)([a-z%]*)$/i.exec(x || '');
      return m && UNIT.hasOwnProperty(m[2].toLowerCase()) ? parseFloat(m[1]) * UNIT[m[2].toLowerCase()] : NaN;
    }
    function mul() {
      var r = atom(), o;
      while (list[i] === '*' || list[i] === '/') { o = list[i++]; if (o === '*') r *= atom(); else r /= atom(); }
      return r;
    }
    function add() {
      var r = mul(), o;
      while (list[i] === '+' || list[i] === '-') { o = list[i++]; if (o === '+') r += mul(); else r -= mul(); }
      return r;
    }
    var r = add();
    return i === list.length ? r : NaN;
  }

  function px(n) { return Math.round(n * 1000) / 1000 + 'px'; }

  function pick(kind, args) {
    var n = args.map(sum), i, best, bare = args.every(function (a) { return /^[\d.\s+*\/()-]+$/.test(a); });
    if (kind === 'clamp' && args.length === 3) {
      if (n[0] === n[0] && n[1] === n[1] && n[2] === n[2]) return px(Math.max(n[0], Math.min(n[1], n[2])));
      return /%/.test(args[1]) ? args[1] : args[0];
    }
    if (n.every(function (x) { return x === x; })) { best = Math[kind].apply(Math, n); return bare ? String(best) : px(best); }
    for (i = 0; i < args.length; i++) if (/%/.test(args[i]) && kind === 'min') return args[i];         // min(600px, 100%): the screen is narrow
    for (i = 0; i < args.length; i++) if (n[i] === n[i]) return args[i];
    return args[0];
  }

  function alpha(a) { return a === undefined ? 1 : /%$/.test(a) ? parseFloat(a) / 100 : parseFloat(a); }

  function rgba(r, g, b, a) {
    function c(x) { return Math.max(0, Math.min(255, Math.round(x))); }
    return a >= 1 ? 'rgb(' + c(r) + ',' + c(g) + ',' + c(b) + ')' : 'rgba(' + c(r) + ',' + c(g) + ',' + c(b) + ',' + Math.round(a * 1000) / 1000 + ')';
  }

  function lab(L, A, B, al) {
    var l = Math.pow(L + 0.3963377774 * A + 0.2158037573 * B, 3), m = Math.pow(L - 0.1055613458 * A - 0.0638541728 * B, 3), s = Math.pow(L - 0.0894841775 * A - 1.291485548 * B, 3);
    function g(x) { return 255 * (x <= 0.0031308 ? 12.92 * x : 1.055 * Math.pow(x, 1 / 2.4) - 0.055); }
    return rgba(g(4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s), g(-1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s), g(-0.0041960863 * l - 0.7034186147 * m + 1.707614701 * s), al);
  }

  function parts(a) {                                       // "1 2 3 / 50%" -> [[1, 2, 3], alpha]; null when it is written the old way
    var c = a.split('/'), n = split(c[0].replace(/,/g, ' ').trim(), ' ').filter(String), al = c[1] && c[1].trim();
    if (n.length === 4 && al === undefined) al = n.pop();
    return n.length === 3 ? [n, alpha(al)] : null;
  }

  function colours(v) {
    v = each(v, 'color-mix', function (a) {
      var c = split(a, ','), m = /^(.*?)\s+([\d.]+)%$/.exec(c[1] || ''), o = m ? colours(m[1]) : c[1] && colours(c[1]), h;
      if (!o) return null;
      if (m && /transparent/.test(c[2] || '')) {
        if ((h = /^rgba?\(([^)]+)\)$/.exec(o))) { h = h[1].split(','); return rgba(+h[0], +h[1], +h[2], (h[3] === undefined ? 1 : +h[3]) * m[2] / 100); }
        if ((h = /^#([\da-f]{3}|[\da-f]{6})$/i.exec(o))) { h = hex(h[1]); return rgba(h[0], h[1], h[2], m[2] / 100); }
      }
      return o;
    });
    ['oklch', 'oklab'].forEach(function (k) {
      if (v) v = each(v, k, function (a) {
        var p = parts(a), L, h;
        if (!p || /from/.test(a)) return null;
        L = /%/.test(p[0][0]) ? parseFloat(p[0][0]) / 100 : parseFloat(p[0][0]) || 0;
        if (k === 'oklab') return lab(L, parseFloat(p[0][1]) || 0, parseFloat(p[0][2]) || 0, p[1]);
        h = (parseFloat(p[0][2]) || 0) * Math.PI / 180;
        return lab(L, (/%/.test(p[0][1]) ? 0.004 : 1) * (parseFloat(p[0][1]) || 0) * Math.cos(h), (/%/.test(p[0][1]) ? 0.004 : 1) * (parseFloat(p[0][1]) || 0) * Math.sin(h), p[1]);
      });
    });
    ['rgba', 'rgb', 'hsla', 'hsl'].forEach(function (k) {
      if (v) v = each(v, k, function (a) {
        var p = /[\s\/%]/.test(a.trim()) || k.length === 3 ? parts(a) : null, n;
        if (!p) return /from|calc/.test(a) ? null : k + '(' + a + ')';
        if (k.charAt(0) === 'h') return 'hsla(' + parseFloat(p[0][0]) + ',' + parseFloat(p[0][1]) + '%,' + parseFloat(p[0][2]) + '%,' + p[1] + ')';
        n = p[0].map(function (x) { return parseFloat(x) * (/%$/.test(x) ? 2.55 : 1) || 0; });
        return rgba(n[0], n[1], n[2], p[1]);
      });
    });
    return v && v.replace(/(^|[\s,(])#([\da-f]{8}|[\da-f]{4})(?![\w-])/gi, function (_m, b, x) {
      var h = hex(x);
      return b + rgba(h[0], h[1], h[2], h[3] / 255);
    });
  }

  function hex(x) {
    var o = [], i, n = x.length < 5 ? 1 : 2;
    for (i = 0; i < x.length; i += n) o.push(parseInt(n === 1 ? x.charAt(i) + x.charAt(i) : x.substr(i, 2), 16));
    return o;
  }

  function gradient(kind) {
    return function (a) {
      var c = split(a, ','), m, side = {top: 'bottom', bottom: 'top', left: 'right', right: 'left'};
      c = c.map(function (x, i) { return i ? x.replace(/^(.*\S)\s+(-?[\d.]+(?:%|px))\s+(-?[\d.]+(?:%|px))$/, '$1 $2,$1 $3') : x; });
      if (kind === 'linear') {
        if ((m = /^to\s+(\w+)(?:\s+(\w+))?/.exec(c[0]))) c[0] = side[m[1]] + (m[2] ? ' ' + side[m[2]] : '');
        else if ((m = /^(-?[\d.]+)(deg|turn|rad)?$/.exec(c[0]))) c[0] = Math.round((90 - m[1] * (m[2] === 'turn' ? 360 : m[2] === 'rad' ? 180 / Math.PI : 1)) * 100) / 100 + 'deg';
      } else if ((m = /^(.*?)\s*\bat\s+(.+)$/.exec(c[0]))) c[0] = m[2] + (m[1] ? ',' + m[1] : '');
      return '-webkit-' + kind + '-gradient(' + c.join(',') + ')';
    };
  }

  function value(v) {                                       // null = cannot be said in Safari 6
    if (!/[(#]|\d[sdl]v|unset|revert|-content|sticky/.test(v)) return v;
    v = each(v, 'env', function (a) { var c = split(a, ','); return c.length > 1 ? c[1] : '0px'; });
    if (v === null) return v;
    v = v.replace(/(\d)[sdl]v([hw])\b/g, '$1v$2');
    var turn = 0;
    while (/(?:^|[^\w-])(?:min|max|clamp)\(/.test(v) && turn++ < 6) {
      ['min', 'max', 'clamp'].forEach(function (k) {
        if (v) v = each(v, k, function (a) { return /(?:^|[^\w-])(?:min|max|clamp)\(/.test(a) ? k + '(' + a + ')' : pick(k, split(a, ',')); });
      });
      if (!v) return null;
      v = v.replace(/(^|[^\w-])(min|max|clamp)\((?=[^()]*(?:min|max|clamp)\()/g, function (_m, b, k) { return b + k + '('; });
    }
    v = each(v, 'calc', function (a) {
      var n = sum(a), plain = /^[\d.\s+*\/()-]+$/.test(a);
      return n === n ? plain ? String(Math.round(n * 1e4) / 1e4) : px(n) : '-webkit-calc(' + a.replace(/\bcalc\(/g, '(') + ')';
    });
    if (v) v = colours(v);
    ['linear', 'radial'].forEach(function (k) {
      if (v) v = each(v, k + '-gradient', gradient(k));
      if (v) v = each(v, 'repeating-' + k + '-gradient', function (a) { return gradient(k)(a).replace('-webkit-', '-webkit-repeating-'); });
    });
    if (v && /conic-gradient\(|light-dark\(|(?:^|[\s,])(?:lab|lch|color)\(/.test(v)) return null;
    return v;
  }

  // one declaration -> lines for Safari 6 ([] = nothing); wrap = the rule lets its boxes wrap
  function declare(p, v, rule) {
    var bang = /\s*!\s*important\s*$/i.test(v) ? ' !important' : '', w, m, i, o = [];
    function out(a, b) { o.push(a + ':' + b + bang); }
    if (bang) v = v.replace(/\s*!\s*important\s*$/i, '');
    v = value(v);
    if (v === null || v === '') return o;
    if (/^(?:unset|revert|revert-layer)$/.test(v)) v = INHERITS.test(p) ? 'inherit' : 'initial';
    w = v.toLowerCase();
    if (p === 'display') {
      m = {flex: '-webkit-box', 'inline-flex': '-webkit-inline-box', grid: 'block', 'inline-grid': 'inline-block', 'flow-root': 'block', contents: 'block'}[w];
      if (w === 'flex' && rule.wrap) m = 'block';
      if (w === 'flex' && m !== 'block') rule.box = 1;
      out(p, m || v);
    } else if (p === 'flex-direction' || p === 'flex-flow') {
      if (/column/.test(w)) out('-webkit-box-orient', 'vertical'); else if (/row/.test(w)) out('-webkit-box-orient', 'horizontal');
      if (/column|row/.test(w)) out('-webkit-box-direction', /reverse/.test(w) ? 'reverse' : 'normal');
    } else if (p === 'flex-wrap') {
      if (/^wrap/.test(w) && !rule.flex) out('display', 'block');
    } else if (p === 'justify-content') {
      if (PACK[w]) out('-webkit-box-pack', PACK[w]);
    } else if (p === 'align-items') {
      if (ALIGN[w]) out('-webkit-box-align', ALIGN[w]);
    } else if (p === 'flex' || p === 'flex-grow') {
      out('-webkit-box-flex', w === 'auto' ? '1' : /^[\d.]+/.test(w) ? parseFloat(w) : '0');
    } else if (p === 'order') {
      out('-webkit-box-ordinal-group', String(Math.max(1, (parseInt(w, 10) || 0) + 1)));
    } else if (/^(?:flex-shrink|flex-basis|grid|place-|align-|justify-|gap$|row-gap$|contain|will-change|aspect-ratio|object-|scroll-|overscroll|container|content-visibility|accent-color|isolation|mix-blend|backdrop|touch-action|inset-area)/.test(p)) {
      return o;
    } else if (p === 'position' && w === 'sticky') out(p, '-webkit-sticky');
    else if (/^overflow/.test(p) && w === 'clip') out(p, 'hidden');
    else if (p === 'inset' || p === 'inset-inline' || p === 'inset-block') {
      m = split(v, ' ');
      if (p !== 'inset') { i = p === 'inset-inline' ? ['left', 'right'] : ['top', 'bottom']; out(i[0], m[0]); out(i[1], m[1] || m[0]); } else {
        out('top', m[0]); out('right', m[1] || m[0]); out('bottom', m[2] || m[0]); out('left', m[3] || m[1] || m[0]);
      }
    } else if ((m = /^(margin|padding|border)-(inline|block)(-color|-width|-style)?$/.exec(p))) {
      i = m[1] === 'border' ? [v] : split(v, ' ');
      w = m[2] === 'inline' ? ['left', 'right'] : ['top', 'bottom'];
      out(m[1] + '-' + w[0] + (m[3] || ''), i[0]);
      out(m[1] + '-' + w[1] + (m[3] || ''), i[1] || i[0]);
    } else if ((m = /^(margin|padding|border|inset)-((?:inline|block)-(?:start|end))(-\w+)?$/.exec(p))) out((m[1] === 'inset' ? '' : m[1] + '-') + SIDE[m[2]] + (m[3] || ''), v);
    else if ((m = /^(min-|max-)?(inline|block)-size$/.exec(p))) out((m[1] || '') + (m[2] === 'inline' ? 'width' : 'height'), v);
    else {
      if (/^(?:min-|max-)?(?:width|height)$/.test(p)) v = v.replace(/^(?:-moz-)?(fit|min|max)-content$/, '-webkit-$1-content');
      if (/^transition/.test(p)) v = v.replace(/(^|[\s,])(transform|filter)\b/g, '$1-webkit-$2');
      if (PRE.test(p)) out('-webkit-' + p, v); else if (p === 'background-clip' && w === 'text') out('-webkit-background-clip', 'text'); else out(p, v);
    }
    return o;
  }

  // ---- conditions and selectors --------------------------------------------------------------------------------------------------------
  function supports(q) {                                    // what the lines above make possible counts as possible
    var c;
    q = q.trim();
    if (/^not\b/.test(q)) return !supports(q.slice(3));
    c = q.split(/\)\s*and\s*\(/);
    if (c.length > 1) return c.every(function (x) { return supports(x); });
    c = q.split(/\)\s*or\s*\(/);
    if (c.length > 1) return c.some(function (x) { return supports(x); });
    if (/selector\(/.test(q)) return !BADSEL.test(q);
    return !/grid|aspect-ratio|object-fit|backdrop|container|-moz-|-ms-|animation-timeline|text-wrap|overflow:\s*clip|content-visibility|\blch|\blab\(|color\(|font-variation|anchor|shape-outside|mask-composite/.test(q);
  }

  function media(q) {                                       // null = never
    var l = split(q, ',').filter(function (x) { return !/prefers-color-scheme:\s*dark|prefers-reduced-motion:\s*reduce|forced-colors:\s*active|prefers-contrast:\s*(?:more|less)|display-mode:\s*(?:standalone|fullscreen)/.test(x); }).map(function (x) {
      x = x.replace(/\(\s*([\d.]+\w+)\s*<=?\s*width\s*<=?\s*([\d.]+\w+)\s*\)/g, '(min-width:$1) and (max-width:$2)');
      x = x.replace(/\(\s*(width|height)\s*>=?\s*([^)]+?)\s*\)/g, '(min-$1:$2)').replace(/\(\s*(width|height)\s*<\s*([\d.]+)px\s*\)/g, function (_m, a, b) { return '(max-' + a + ':' + (b - 0.02) + 'px)'; });
      x = x.replace(/\(\s*(width|height)\s*<=?\s*([^)]+?)\s*\)/g, '(max-$1:$2)');
      x = x.replace(/(\bnot\s+)?\((?:prefers-color-scheme:\s*light|prefers-reduced-motion:\s*no-preference|prefers-contrast:\s*no-preference|forced-colors:\s*none|hover:\s*none|pointer:\s*coarse|any-pointer:\s*coarse|any-hover:\s*none|scripting:\s*enabled)\)/g, function (_m, n) { return n ? '(max-width:1px)' : '(min-width:1px)'; });
      return x.replace(/\((?:any-)?hover(?::\s*hover)?\)|\((?:any-)?pointer:\s*(?:fine|none)\)/g, '(max-width:1px)');
    });
    return l.length ? l.join(',') : null;
  }

  function selector(s) {
    return split(s, ',').map(function (x) {
      var i, e, a, n = 0;
      while ((i = x.search(/:(?:is|where)\(/)) >= 0 && n++ < 8) {
        e = close(x, x.indexOf('(', i));
        if (e < 0) return '';
        a = split(x.slice(x.indexOf('(', i) + 1, e), ',').filter(function (y) { return !BADSEL.test(y); });
        if (!a.length) return '';
        if (a.length === 1) x = !i || /[\s>+~]/.test(x.charAt(i - 1)) || /^[.#:\[]/.test(a[0]) && !/[\s>+~]/.test(a[0]) ? x.slice(0, i) + a[0] + x.slice(e + 1) : '';
        else if (a.some(function (y) { return /[\s>+~]/.test(y); })) return a.map(function (y) { return selector(x.slice(0, i) + y + x.slice(e + 1)); }).filter(String).join(',');
        else x = x.slice(0, i) + ':-webkit-any(' + a.join(',') + ')' + x.slice(e + 1);
      }
      x = x.replace(/:not\(([^()]*,[^()]*)\)/g, function (_m, l) { return l.split(',').map(function (y) { return ':not(' + y.trim() + ')'; }).join(''); });
      return /::?placeholder(?!-shown)/.test(x) ? x.replace(/::placeholder/g, '::-webkit-input-placeholder') : BADSEL.test(x) ? '' : x;
    }).filter(String).join(',');
  }

  function join(up, s) {                                    // nesting
    if (!up) return s;
    return split(s, ',').map(function (x) {
      return split(up, ',').map(function (u) { return x.indexOf('&') >= 0 ? x.replace(/&/g, u) : u + ' ' + x; }).join(',');
    }).join(',');
  }

  // ---- first walk: the values of --x ----------------------------------------------------------------------------------------------------
  function pair(d) {
    var i = d.indexOf(':');
    return i > 0 ? [d.slice(0, i).trim(), d.slice(i + 1).trim()] : null;
  }

  function learn(n, off) {
    n.k.forEach(function (x) {
      var m, root;
      if (x.k) {
        if (/^@(?:-webkit-|-moz-)?(?:keyframes|font-face|page|property)/.test(x.h)) {
          if (/^@property/.test(x.h)) x.k.forEach(function (y) { var p = y.d && pair(y.d); if (p && p[0] === 'initial-value' && !some.hasOwnProperty(x.h.slice(9).trim())) some[x.h.slice(9).trim()] = p[1]; });
          return;
        }
        m = /^@media\s*(.*)$/.exec(x.h);
        learn(x, off || m && !fits(m[1]) || /^@supports/.test(x.h) && !supports(x.h.slice(9)) || /^@container/.test(x.h));
        return;
      }
      if (off || x.d.slice(0, 2) !== '--' || !(m = pair(x.d))) return;
      m[1] = m[1].replace(/\s*!\s*important\s*$/i, '');
      root = split(n.h, ',').some(function (s) { return /^(?:html|body|:root|:host|\*|:where\((?:html|:root)\))(?:$|[\[.:](?!.*(?:dark|contrast|night)))/.test(s) && !/^:root:not/.test(s) || /^:is\(:root/.test(s) || s === '&' || !s; });
      if (root) vars[m[0]] = m[1]; else if (!some.hasOwnProperty(m[0])) some[m[0]] = m[1];
    });
  }

  function fits(q) {
    q = media(q);
    if (q === null) return false;
    if (typeof window !== 'undefined' && window.matchMedia) return window.matchMedia(q).matches;
    return split(q, ',').some(function (x) {                // node: a phone of 320 points
      var m = /min-width:\s*([\d.]+)(px|r?em)/.exec(x), k = /max-width:\s*([\d.]+)(px|r?em)/.exec(x);
      return !/print/.test(x) && !(m && m[1] * (m[2] === 'px' ? 1 : 16) > 320) && !(k && k[1] * (k[2] === 'px' ? 1 : 16) < 320);
    });
  }

  // ---- second walk: the sheet for Safari 6 ----------------------------------------------------------------------------------------------
  function body(n, frame) {
    var own = null, rule = {}, o = [], l = n.k.filter(function (x) { return x.d; });
    l.forEach(function (x) {
      var p = pair(x.d);
      x.p = p;
      if (!p) return;
      if (p[0].slice(0, 2) === '--') (own = own || {})[p[0]] = p[1].replace(/\s*!\s*important\s*$/i, '');
      else if (/^flex-(?:wrap|flow)$/i.test(p[0]) && /\bwrap\b/.test(p[1]) && !/column/.test(p[1])) rule.wrap = 1;
      else if (p[0] === 'display') rule.flex = 1;
    });
    l.forEach(function (x) {
      var p = x.p, v;
      if (!p || p[0].slice(0, 2) === '--') return;
      v = subst(p[1], own, 0);
      if (v !== null) o.push.apply(o, declare(p[0].toLowerCase(), v.trim(), frame ? {} : rule));
    });
    return {t: o.join(';'), box: rule.box};
  }

  function write(n, up, o, base) {
    n.k.forEach(function (x) {
      var h, m, b, s, i;
      if (x.d) {
        if (/^@import/i.test(x.d) && !up) o.unshift(x.d + ';');
        else if (/^@charset/i.test(x.d)) return;
        return;
      }
      h = x.h;
      if (h.charAt(0) !== '@') {
        s = selector(join(up, h));
        if (!s) return;
        b = body(x);
        if (b.t) o.push(s + '{' + b.t + '}');
        if (b.box && boxes.length < 1500) boxes.push(s);
        if (x.k.some(function (y) { return y.k; })) write({k: x.k.filter(function (y) { return y.k; })}, join(up, h), o, base);
        return;
      }
      if ((m = /^@(?:-webkit-)?keyframes\s+(.+)$/i.exec(h))) {
        o.push('@-webkit-keyframes ' + m[1] + '{' + x.k.filter(function (y) { return y.k; }).map(function (y) { return y.h + '{' + body(y, true).t + '}'; }).join('') + '}');
        return;
      }
      if (/^@(?:font-face|page|-webkit-)/i.test(h)) {
        o.push(h + '{' + x.k.map(function (y) { return y.d || ''; }).join(';') + '}');
        return;
      }
      m = /^@(\w+)\s*([\s\S]*)$/.exec(h);
      if (!m || !/^(?:media|supports|layer|scope)$/.test(m[1]) || m[1] === 'supports' && !supports(m[2])) return;
      s = m[1] === 'media' ? media(m[2]) : '';
      if (s === null) return;
      i = up && x.k.some(function (y) { return y.d; }) ? {k: [{h: '&', k: x.k}]} : x;       // nested @media with lines of its own
      if (!s) { write(i, up, o, base); return; }
      b = [];
      write(i, up, b, base);
      if (b.length) o.push('@media ' + s + '{' + b.join('') + '}');
    });
  }

  function whole(t, base) {                                 // addresses are taken from the sheet's own place
    if (!base) return t;
    return t.replace(/url\(\s*(?:"([^"]*)"|'([^']*)'|([^"'()\s]+))\s*\)|(@import\s+)(?:"([^"]*)"|'([^']*)')/gi, function (m, a, b, c, i, d, e) {
      var u = a || b || c || d || e;
      if (!u || /^(?:data:|#|about:|blob:)/i.test(u)) return m;
      return (i || '') + 'url("' + base(u) + '")';
    });
  }

  return {
    need: function (t) { return NEED.test(t); },
    learn: function (t) { var n = parse(t); learn(n, false); return n; },
    list: function (n) {                                    // the rules one after the other, so that the work can be done in small pieces
      var o = [];
      (function open(k) { k.forEach(function (x) { if (x.k && /^@layer/.test(x.h)) open(x.k); else o.push(x); }); }(n.k));
      return o;
    },
    write: function (n, base) { var o = []; write(n, '', o, base); return whole(o.join('\n'), base); },
    line: function (t) { return body(parse('a{' + t + '}').k[0]).t; },
    rule: function (t) { var o = []; write(parse(t), '', o); return o; },
    boxes: function () { var b = boxes; boxes = []; return b; },
    forget: function () { vars = {}; some = {}; boxes = []; },
    vars: function () { return vars; }
  };
}());
if (typeof module !== 'undefined' && module.exports) module.exports = leoCss;
