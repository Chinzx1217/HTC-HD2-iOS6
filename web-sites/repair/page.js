// page.js   what happens in the page: its style sheets in the words of Safari 6, pictures with only new kinds of addresses, and the reading mode.
// Everything that changes a page runs only where leoFull is true (the list in tools/pack_js.py); elsewhere there is only the reading mode.
// Only the outermost page. A sheet of another site is only used when that site allows it; no cookies go with such a request. ES5 only.
(function (w, d) {
  'use strict';
  if (w.top !== w || w.__leoPage) return;
  Object.defineProperty(w, '__leoPage', {value: 1});
  var slice = Array.prototype.slice, LIMIT = 700000, used = 0, seen = [], busy = false, again = false, boxes = [], reading = null;

  function absolute(base) {
    var doc = d.implementation.createHTMLDocument(''), b = doc.createElement('base'), a = doc.createElement('a');
    b.href = base; doc.head.appendChild(b); doc.body.appendChild(a);
    return function (u) { a.href = u; return a.href.replace(/"/g, '%22'); };
  }
  function text(url, f) {
    var x = new XMLHttpRequest(), done = false, t;
    function end(s) { if (!done) { done = true; clearTimeout(t); f(s); } }
    x.onload = function () { end(x.status === 200 && /^text\/css/i.test(x.getResponseHeader('Content-Type') || '') ? x.responseText : null); };
    x.onerror = function () { end(null); };
    t = setTimeout(function () { end(null); x.abort(); }, 20000);
    try { x.open('GET', url, true); x.send(); } catch (e) { end(null); }
  }

  // ---- style sheets ------------------------------------------------------------------------------------------------------------------------
  function wanted() {
    return slice.call(d.querySelectorAll('style, link[rel~="stylesheet"]')).filter(function (e) {
      if (seen.indexOf(e) >= 0 || e.id === 'leo-style' || e.hasAttribute('data-leo')) return false;
      if (e.media && w.matchMedia && !w.matchMedia(e.media).matches) return false;
      return e.nodeName === 'STYLE' ? /\S/.test(e.textContent) : !!e.href && !e.disabled;
    });
  }
  function repair() {
    if (busy) { again = true; return; }
    var list = wanted(), left = list.length, jobs = [];
    if (!left) return;
    busy = true;
    list.forEach(function (e, i) {
      seen.push(e);
      function got(t) {
        if (t !== null && used + t.length < LIMIT) { used += t.length; jobs[i] = {e: e, t: t, n: leoCss.need(t)}; }
        if (!--left) work(jobs.filter(Boolean));
      }
      if (e.nodeName === 'STYLE') got(e.textContent); else text(e.href, got);
    });
  }
  function work(jobs) {                                     // in small pieces, so that the page can be moved meanwhile
    var i = 0, j = 0, k = null, o;
    function slow() {
      var t = Date.now();
      try {
        while (Date.now() - t < 35) {
          if (i < jobs.length) { jobs[i].tree = leoCss.learn(jobs[i].t); jobs[i].t = null; i++; continue; }
          if (j >= jobs.length) { end(); return; }
          if (!jobs[j].n) { j++; continue; }
          if (!k) { k = leoCss.list(jobs[j].tree); jobs[j].tree = null; jobs[j].at = 0; o = []; jobs[j].base = jobs[j].e.nodeName === 'LINK' ? absolute(jobs[j].e.href) : null; }
          o.push(leoCss.write({k: k.slice(jobs[j].at, jobs[j].at + 25)}, jobs[j].base));
          jobs[j].at += 25;
          if (jobs[j].at >= k.length) { put(jobs[j].e, o.join('\n')); k = null; j++; }
        }
      } catch (e) {                                         // this sheet stays as it is, the others go on
        if (i < jobs.length) jobs.splice(i, 1); else { k = null; j++; }
      }
      setTimeout(slow, 10);
    }
    function end() {
      boxes = boxes.concat(leoCss.boxes()).slice(0, 1500);
      busy = false;
      setTimeout(fit, 50);
      if (again) { again = false; setTimeout(repair, 200); }
    }
    slow();
  }
  function put(e, t) {
    var s;
    if (!e.parentNode) return;
    if (e.nodeName === 'STYLE') { e.textContent = t; return; }
    s = d.createElement('style');
    s.setAttribute('data-leo', '');
    if (e.media) s.media = e.media;
    s.textContent = t;
    e.parentNode.insertBefore(s, e.nextSibling);
    e.disabled = true;
  }
  // The old boxes do not shrink a long text by themselves: give the text the room that is left; if that does not help, one below the other.
  function fit() {
    var t = Date.now(), n = 0, i, l, j, e, wide = w.innerWidth;
    for (i = 0; i < boxes.length && n < 500 && Date.now() - t < 400; i++) {
      try { l = d.querySelectorAll(boxes[i]); } catch (x) { continue; }
      for (j = 0; j < l.length && n < 500; j++, n++) {
        e = l[j];
        if (!e.offsetWidth || e.scrollWidth <= e.clientWidth + 1 && e.offsetWidth <= wide || w.getComputedStyle(e).display !== '-webkit-box' || /auto|scroll/.test(w.getComputedStyle(e).overflowX)) continue;
        slice.call(e.children).forEach(function (c) { if (c.innerText && c.innerText.length > 12) { c.style.webkitBoxFlex = '1'; c.style.minWidth = '0'; c.style.maxWidth = '100%'; } });
        if (e.scrollWidth > e.clientWidth + 1 || e.offsetWidth > wide) e.style.display = 'block';
      }
    }
  }
  // Text that waits for a script to fade it in. Only what stands in the page itself: menus and windows that lie over it stay as they are.
  function reveal() {
    var l = d.querySelectorAll('h1,h2,h3,h4,p,article,section,main,li,img'), i, e, c, over, t = Date.now(), dim;
    for (i = 0; i < l.length && i < 700 && Date.now() - t < 500; i++) {
      for (e = l[i], over = false, dim = []; e && e.nodeType === 1 && !over; e = e.parentNode) {
        c = w.getComputedStyle(e);
        if (/absolute|fixed/.test(c.position) || c.display === 'none') over = true;
        if (c.opacity < 0.05 || c.visibility === 'hidden' && !dim.length) dim.push(e);
      }
      if (!over) dim.forEach(function (x) { x.style.setProperty('opacity', '1', 'important'); x.style.visibility = 'visible'; x.style.webkitTransform = 'none'; x.style.webkitAnimation = 'none'; });
    }
  }
  (function () {                                            // sheets that scripts write line by line
    var P = w.CSSStyleSheet && w.CSSStyleSheet.prototype, old = P && P.insertRule;
    if (old && leoFull) P.insertRule = function (t, i) {
      var o;
      if (leoCss.need(t)) try { o = leoCss.rule(t); if (o.length) t = o.join(''); else t = '.leo-none{}'; } catch (e) { }
      try { return old.call(this, t, i === undefined ? this.cssRules.length : i); } catch (e) { return old.call(this, '.leo-none{}', i === undefined ? this.cssRules.length : i); }
    };
  }());

  // ---- lines in the page itself, pictures -------------------------------------------------------------------------------------------------------
  function old(u) { return u.replace(/(\.(?:jpe?g|png|gif))\.(?:webp|avif)(?=$|\?)/i, '$1'); }
  // Safari 6 cannot read WebP and AVIF. Many picture servers have the same picture as JPEG; asked for only after the first one has failed.
  if (leoFull) d.addEventListener('error', function (v) {
    var e = v.target, u, n;
    if (!e || e.nodeName !== 'IMG' || e.__leoTry || !(u = e.src) || !/webp|avif|f_auto|auto=format|format(?:=|:|,)auto/i.test(u)) return;
    e.__leoTry = 1;
    n = old(u).replace(/([?&](?:format|fm|f|output|ext|type|imageMogr2\/format)[=\/])(?:webp|avif|auto)/ig, '$1jpg').replace(/auto=format(?:%2C|,)?/ig, 'fm=jpg&').replace(/\bf_(?:auto|webp|avif)\b/g, 'f_jpg').replace(/format([:,])(?:webp|avif|auto)/ig, 'format$1jpeg').replace(/_\.(?:webp|avif)$/i, '');
    if (n !== u) e.src = n;
  }, true);
  function small(list) {                                    // the smallest picture that is still sharp here
    var best = null, need = w.innerWidth * (w.devicePixelRatio || 1);
    list.split(/,\s+|,(?=https?:|\/)/).forEach(function (x) {
      var m = /^\s*(\S+)(?:\s+([\d.]+)([wx]))?/.exec(x), n;
      if (!m || !m[1]) return;
      n = m[3] === 'w' ? +m[2] : (m[2] || 1) * need / (w.devicePixelRatio || 1);
      if (!best || (n >= need ? best[1] < need || n < best[1] : n > best[1])) best = [m[1], n];
    });
    return best && old(best[0]);
  }
  function pictures() {
    var l = d.getElementsByTagName('img'), i, e, u, s, p;
    for (i = 0; i < l.length; i++) {
      e = l[i];
      if (e.__leo) continue;
      u = e.getAttribute('src');
      if (u && /placeholder/i.test(u) && (e.nextElementSibling || e.previousElementSibling || e).nodeName === 'IMG' && e.parentNode.getElementsByTagName('img').length === 2) { e.__leo = 1; e.style.display = 'none'; continue; }
      if (u && !/^data:image\/(?:gif|svg)|^data:,/.test(u)) { if (/\.(?:webp|avif)(?:$|\?)/i.test(u) && old(u) !== u) e.src = old(u); if (e.complete) e.__leo = 1; continue; }
      s = e.getAttribute('data-src') || e.getAttribute('data-lazy-src') || e.getAttribute('data-original');
      u = s && !/^\{|\s/.test(s) ? s : small(e.getAttribute('srcset') || e.getAttribute('data-srcset') || '');
      p = e.parentNode;
      if (!u && p && p.nodeName === 'PICTURE') slice.call(p.getElementsByTagName('source')).forEach(function (x) {
        if (!/webp|avif|jxl/.test(x.type || x.getAttribute('type') || '') && x.getAttribute('srcset')) u = small(x.getAttribute('srcset'));
      });
      if (u) { e.__leo = 1; e.src = u; }
    }
  }
  function lines() {
    var l = d.querySelectorAll('[style*="var("],[style*="flex"],[style*="grid"],[style*="clamp("],[style*="calc("],[style*="inset"]'), i, e, t;
    for (i = 0; i < l.length && i < 800; i++) {
      e = l[i];
      if (e.__leoLine) continue;
      e.__leoLine = 1;
      t = e.getAttribute('style');
      if (leoCss.need(t)) e.setAttribute('style', leoCss.line(t));
    }
  }

  // ---- reading mode ---------------------------------------------------------------------------------------------------------------------------
  var LANG = (navigator.language || 'en').toLowerCase(), WORDS = /^zh-(?:tw|hk|hant)/.test(LANG) ? ['閱讀模式', '這個網站需要較新的瀏覽器。以下是頁面自帶的文字。', '這個網站只能在較新的瀏覽器中使用，它沒有送出 Safari 能顯示的文字。', '顯示原網頁', '搜尋「%」', '這個頁面上的連結'] :
    /^zh/.test(LANG) ? ['阅读模式', '这个网站需要较新的浏览器。以下是页面自带的文字。', '这个网站只能在较新的浏览器中使用，它没有发来 Safari 能显示的文字。', '显示原网页', '搜索“%”', '这个页面上的链接'] :
    /^ja/.test(LANG) ? ['リーディングモード', 'このサイトには新しいブラウザが必要です。ページに含まれるテキストを表示しています。', 'このサイトは新しいブラウザでしか使えません。Safari で表示できるテキストが送られてきませんでした。', '元のページを表示', '「%」を検索', 'このページのリンク'] :
    ['Reading Mode', 'This site needs a newer browser. This is the text that came with the page.', 'This site only works in a newer browser. It sent no text that Safari can show.', 'Show Original Page', 'Search for “%”', 'Links on This Page'];
  var KEYS = {articleBody: 1, headline: 1, description: 1, text: 1, body: 1, content: 1, caption: 1, summary: 1, title: 1};

  function clean(t) { return String(t).replace(/<(script|style)[\s\S]*?<\/\1>/gi, ' ').replace(/<\/(?:p|div|li|h\d)>|<br[^>]*>/gi, '\n').replace(/<[^>]*>/g, ' ').replace(/&nbsp;/g, ' ').replace(/&quot;/g, '"').replace(/&#0?39;|&rsquo;/g, '\u2019').replace(/&lt;/g, '<').replace(/&gt;/g, '>').replace(/&amp;/g, '&').replace(/[ \t]+/g, ' ').trim(); }
  function meta(names) {
    var i, e;
    for (i = 0; i < names.length; i++) { e = d.querySelector('meta[property="' + names[i] + '"],meta[name="' + names[i] + '"]'); if (e && e.getAttribute('content')) return e.getAttribute('content').trim(); }
    return '';
  }
  function gather(manual) {
    var got = {}, o = [], links = [], letters = 0, budget = 60000, root, best = 0, score = [];
    function put(kind, t) {
      t = clean(t);
      if (t.length < 2 || got['$' + t] || budget < 0) return;
      got['$' + t] = 1; budget -= t.length; letters += t.length;
      o.push([kind, t]);
    }
    function walk(x, k, depth) {
      if (depth > 14 || budget < 0) return;
      if (typeof x === 'string') {
        if (KEYS[k] === 1 && x.length > 40 && /\s|[\u3040-\u9fff]/.test(x) && !/^(?:https?:|[{<\[]|data:)|enable javascript|;\s*\w+:/i.test(x)) x.split(/\n+/).forEach(function (y) { put('p', y); });
      } else if (x && typeof x === 'object') Object.keys(x).forEach(function (y) { walk(x[y], Array.isArray(x) ? k : y, depth + 1); });
    }
    root = d.body;
    slice.call(d.querySelectorAll('p')).forEach(function (p) {             // the part of the page with the most running text
      var n = p.textContent.length, e = p.parentNode;
      if (n < 60) return;
      [e, e && e.parentNode].forEach(function (y, i) {
        var s;
        if (!y || y === d.body || y.nodeType !== 1) return;
        s = score.filter(function (z) { return z.e === y; })[0];
        if (!s) score.push(s = {e: y, n: 0});
        s.n += i ? n * 0.7 : n;
      });
    });
    score.forEach(function (s) { if (s.n > best) { best = s.n; root = s.e; } });
    if (best < 600) root = d.body;
    slice.call(root.querySelectorAll('h1,h2,h3,h4,p,li,blockquote,pre,td,dt,dd,figcaption')).forEach(function (e) {
      if (budget < 0) return;
      for (var p = e; p && p !== root; p = p.parentNode) if (/^(?:NAV|FOOTER|SCRIPT|STYLE|TEMPLATE|FORM|BUTTON)$/.test(p.nodeName) || p !== e && /^(?:P|LI|BLOCKQUOTE|TD|DD)$/.test(p.nodeName)) return;
      var t = (e.textContent || '').replace(/\s+/g, ' ').trim();
      if (t.length > (/^H/.test(e.nodeName) ? 2 : 24)) put(/^H/.test(e.nodeName) ? 'h' : e.nodeName === 'LI' ? 'li' : 'p', t.replace(/</g, '\u2039'));
    });
    if (letters < 600) slice.call(d.querySelectorAll('script[type="application/ld+json"],script[type="application/json"],script#__NEXT_DATA__')).forEach(function (s) {
      if (s.textContent.length < 1500000) try { walk(JSON.parse(s.textContent), '', 0); } catch (e) { }
    });
    if (letters < 600) slice.call(d.getElementsByTagName('noscript')).forEach(function (n) { var t = clean(n.textContent); if (t.length > 80 && !/javascript/i.test(t)) put('p', t); });
    if (!manual || letters < 1500) slice.call(d.links).forEach(function (a) {
      var t = (a.textContent || '').replace(/\s+/g, ' ').trim();
      if (links.length < 60 && t.length > 14 && t.length < 200 && /^https?:/.test(a.href) && !got['@' + a.href]) { got['@' + a.href] = 1; links.push([t, a.href]); }
    });
    return {title: meta(['og:title', 'twitter:title']) || d.title || location.hostname, about: meta(['og:description', 'description']), picture: meta(['og:image']), list: o, letters: letters, links: links};
  }
  function show(manual) {
    var g = gather(manual), box = d.createElement('div'), css = d.createElement('style'), top = d.createElement('div'), b = d.createElement('a'), host = location.hostname.replace(/^www\.|^m\./, ''), empty = g.letters + g.about.length < 60 && g.links.length < 3, e, ul;
    function line(tag, t, name) { var x = d.createElement(tag); x.textContent = t; if (name) x.className = name; box.appendChild(x); return x; }
    if (manual && empty) return false;
    css.id = 'leo-style';
    css.textContent = 'html.leo-on,html.leo-on body{background:#fbfbf8!important;overflow:auto!important;height:auto!important;opacity:1!important;visibility:visible!important;position:static!important;margin:0!important;padding:0!important;width:auto!important;min-width:0!important}' +
      'html.leo-on body>*{display:none!important}html.leo-on body>#leo-read{display:block!important}#leo-read{padding:14px 16px 40px;font:18px/1.5 Georgia,serif;color:#222;text-align:left;word-wrap:break-word;-webkit-user-select:text}' +
      '#leo-read *{margin:0;padding:0;border:0;background:none;color:inherit;font-family:inherit;max-width:100%}#leo-read h1{font-size:26px;line-height:1.2;margin:14px 0 10px}#leo-read h2{font-size:21px;line-height:1.3;margin:20px 0 6px}#leo-read p,#leo-read li{margin:0 0 14px;list-style:none}' +
      '#leo-read .n{font:13px/1.4 Helvetica,sans-serif;color:#777;border-bottom:1px solid #ddd;padding-bottom:10px}#leo-read .n a{color:#36c;text-decoration:none;display:inline-block;margin-top:8px;font-weight:bold}#leo-read li a,#leo-read .s a{color:#36c;text-decoration:none}#leo-read img{display:block;margin:0 auto 14px;height:auto;max-height:200px}';
    box.id = 'leo-read';
    top.className = 'n';
    top.appendChild(d.createTextNode(manual ? WORDS[0] + ' \u00b7 ' + host : empty ? WORDS[2] : WORDS[1]));
    top.appendChild(d.createElement('br'));
    b.href = '#';
    b.textContent = WORDS[3];
    b.onclick = function () { hide(); return false; };
    top.appendChild(b);
    box.appendChild(top);
    line('h1', g.title);
    if (g.picture && /^https?:/.test(g.picture) && !manual) { e = d.createElement('img'); e.onerror = function () { this.style.display = 'none'; }; e.src = g.picture; box.appendChild(e); }
    if (g.about && !g.list.some(function (x) { return x[1].indexOf(g.about.slice(0, 40)) >= 0; })) line('p', g.about);
    g.list.forEach(function (x) { if (x[1] !== g.title) line(x[0] === 'h' ? 'h2' : 'p', (x[0] === 'li' ? '\u2022 ' : '') + x[1]); });
    if (g.links.length && (!manual || g.letters < 1500)) {
      line('h2', WORDS[5]);
      ul = d.createElement('ul');
      g.links.forEach(function (x) { var l = d.createElement('li'), a = d.createElement('a'); a.href = x[1]; a.textContent = x[0]; l.appendChild(a); ul.appendChild(l); });
      box.appendChild(ul);
    }
    if (empty) { e = line('p', '', 's'); b = d.createElement('a'); b.href = 'https://html.duckduckgo.com/html/?q=' + encodeURIComponent(host); b.textContent = WORDS[4].replace('%', host); e.appendChild(b); }
    (d.head || d.documentElement).appendChild(css);
    d.body.insertBefore(box, d.body.firstChild);
    d.documentElement.className += ' leo-on';
    reading = [box, css, w.pageYOffset];
    w.scrollTo(0, 0);
    return true;
  }
  function hide() {
    if (!reading) return;
    d.documentElement.className = d.documentElement.className.replace(/\s*\bleo-on\b/g, '');
    reading[0].parentNode.removeChild(reading[0]);
    reading[1].parentNode.removeChild(reading[1]);
    w.scrollTo(0, reading[2]);
    reading = null;
  }
  Object.defineProperty(w, 'leoRead', {value: function () { if (reading) hide(); else show(true); }});

  // A page is empty when it shows neither text nor a picture nor something to type or play. Then, and only then, the reading mode comes by itself.
  function empty() {
    var t, l, i, r;
    if (!d.body || d.body.nodeName !== 'BODY' || !d.scripts.length || reading) return false;      // frames, and short pages without scripts, are as they should be
    t = (d.body.innerText || '').replace(/\s+/g, '');
    if (t.length >= 60 && w.getComputedStyle(d.body).opacity !== '0') return false;
    l = d.querySelectorAll('img,input,textarea,select,canvas,video,iframe,object,embed,svg');
    for (i = 0; i < l.length && i < 200; i++) {
      if (l[i].nodeName === 'IMG' && !l[i].naturalWidth || l[i].type === 'hidden') continue;
      r = l[i].getBoundingClientRect();
      if (r.width * r.height > (/^(?:INPUT|TEXTAREA|SELECT)$/.test(l[i].nodeName) ? 600 : 20000) && w.getComputedStyle(l[i]).visibility !== 'hidden') return false;
    }
    return true;
  }
  function judge() { try { if (empty()) show(false); } catch (e) { } }

  // ---- when ----------------------------------------------------------------------------------------------------------------------------------
  function first() {
    var s = d.createElement('style');
    s.setAttribute('data-leo', '');
    s.textContent = 'main,dialog[open],details,summary{display:block}template,dialog,[hidden]{display:none}';
    (d.head || d.documentElement).insertBefore(s, (d.head || d.documentElement).firstChild);
    go();
    if (w.WebKitMutationObserver) new w.WebKitMutationObserver(function (l) {
      var i, j, n;
      for (i = 0; i < l.length; i++) for (j = 0; j < l[i].addedNodes.length; j++) { n = l[i].addedNodes[j]; if (n.nodeType === 1) { later(); return; } }
    }).observe(d.documentElement, {childList: true, subtree: true});
  }
  var wait = 0;
  function later() { if (!wait && !reading) wait = setTimeout(function () { wait = 0; go(); }, 700); }
  function go() { try { repair(); lines(); pictures(); } catch (e) { } }
  if (!leoFull) { }
  else if (d.readyState === 'complete' || d.readyState === 'loaded' || d.readyState === 'interactive') first(); else d.addEventListener('DOMContentLoaded', first, false);
  w.addEventListener('load', function () { setTimeout(judge, 6000); if (!leoFull) return; setTimeout(go, 300); setTimeout(fit, 4000); setTimeout(function () { try { reveal(); } catch (e) { } }, 4500); }, false);
  d.addEventListener('DOMContentLoaded', function () { setTimeout(judge, 25000); }, false);
}(window, document));
