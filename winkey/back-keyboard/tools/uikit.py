"""uikit.py list IMAGE REGEX | dis IMAGE NAME...   methods of one library of the phone's shared cache, and their code with the names of what they
call. IMAGE = /UIKit, /WebKit ...; NAME = "-[Class selector]". Reads RUN55's ROOTFS.HFS only. Idle."""
import bisect
import ctypes
import re
import struct
import sys
from pathlib import Path

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
W = Path(__file__).resolve().parents[3]
sys.path[:0] = [str(W / 'wifi-panel' / 'tools')]
import capstone  # noqa: E402
import dyldcache  # noqa: E402

c = dyldcache.Cache(str(W.parent / 'RUN55' / 'BOOT' / 'ios6' / 'ROOTFS.HFS'))
d = c.d


def head(b):
    o = c.a2o(b)
    p, segs, secs, st = o + 28, [], {}, None
    for _ in range(struct.unpack_from('<I', d, o + 16)[0]):
        k, sz = struct.unpack_from('<2I', d, p)
        if k == 1:
            segs.append(struct.unpack_from('<2I', d, p + 24))
            for i in range(struct.unpack_from('<I', d, p + 48)[0]):
                q = p + 56 + 68 * i
                secs[d[q:q + 16].rstrip(b'\0').decode()] = struct.unpack_from('<2I', d, q + 32)
        elif k == 2:
            st = struct.unpack_from('<4I', d, p + 8)
        elif k == 0x26:
            secs['starts'] = struct.unpack_from('<2I', d, p + 8)
        p += sz
    return segs, secs, st


def u(a):
    try:
        return c.u32(a)
    except (KeyError, struct.error):
        return 0


def text(a):
    try:
        return c.cstr(a)
    except (KeyError, ValueError, struct.error):
        return ''


def methods(b):
    """{address: name}, {offset word: ivar}"""
    out, ivars = {}, {}
    secs = head(b)[1]

    def lst(ml, pre):
        if ml and u(ml):
            es, n = u(ml) & ~3, u(ml + 4)
            for i in range(min(n, 5000)):
                q = ml + 8 + i * es
                out[u(q + 8) & ~1] = '%s %s]' % (pre, text(u(q)))

    a, s = secs.get('__objc_classlist', (0, 0))
    for i in range(0, s, 4):
        k = u(a + i)
        for cls, sign in ((k, '-'), (u(k), '+')):
            ro = u(cls + 16) & ~3
            lst(u(ro + 20), sign + '[' + text(u(ro + 16)))
        ro = u(k + 16) & ~3
        iv = u(ro + 28)
        if iv:
            for j in range(u(iv + 4)):
                q = iv + 8 + j * u(iv)
                ivars[u(q)] = text(u(q + 4))
    a, s = secs.get('__objc_catlist', (0, 0))
    for i in range(0, s, 4):
        k = u(a + i)
        lst(u(k + 8), '-[(%s)' % text(u(k)))
        lst(u(k + 12), '+[(%s)' % text(u(k)))
    return out, ivars


def exports(b):
    st = head(b)[2]
    out = []
    for i in range(st[1]):
        x, t, _s, _d, v = struct.unpack_from('<IBBHI', d, st[0] + 12 * i)
        if t & 0xe == 0xe and v and not t & 0xe0:
            q = st[2] + x
            n = d[q:d.index(b'\0', q)].decode('latin1')
            if n != '<redacted>':
                out.append((v & ~1, n))
    return sorted(out)


image = sys.argv[2]
_n, base = c.find(image)
names, ivars = methods(base)
if sys.argv[1] == 'list':
    for n in sorted(names.values()):
        if re.search(sys.argv[3], n):
            print(n)
    sys.exit()
segs, secs, _st = head(base)
spans = [(head(b)[0][0], n, b) for n, b in c.images]
known = {}


def nm(a):
    a &= ~1
    if a in names:
        return names[a]
    for (lo, sz), n, b in spans:
        if lo <= a < lo + sz:
            if b not in known:
                known[b] = exports(b)
            i = bisect.bisect_right(known[b], (a, '~')) - 1
            if i >= 0 and known[b][i][0] == a:
                return known[b][i][1]
            return n.split('/')[-1] + ':%x' % a
    return hex(a)


def stub(a):
    w = [u(a + 4 * i) for i in range(4)]
    if w[0] >> 16 == 0xe59f and w[2] >> 12 == 0xe59cf:
        return nm(u((w[3] + a + 12) & 0xffffffff))
    return nm(a)


starts, p, cur = [], c.a2o(base) * 0 + secs['starts'][0], base
end = p + secs['starts'][1]
while p < end:
    v = s = 0
    while True:
        b = d[p]
        p += 1
        v |= (b & 127) << s
        s += 7
        if not b & 128:
            break
    if not v:
        break
    cur += v
    starts.append(cur & ~1)
strings = [secs[k] for k in ('__cfstring',) if k in secs]


def note(v):
    if v in ivars:
        return 'ivar ' + ivars[v]
    for a, s in strings:
        if a <= v < a + s:
            return '@"%s"' % text(u(v + 8))
    q = u(v)
    t = text(q) if q else ''
    if q and u(q + 16) and text(u((u(q + 16) & ~3) + 16)).isidentifier():
        return 'class ' + text(u((u(q + 16) & ~3) + 16))
    if 1 < len(t) < 100 and re.fullmatch(r'[\w:.]+', t):
        return t
    if q:
        n = nm(q)
        return n if not re.search(r':[0-9a-f]+$|^0x', n) else ''
    return ''


md = capstone.Cs(capstone.CS_ARCH_ARM, capstone.CS_MODE_THUMB)
for want in sys.argv[3:]:
    hits = [int(want, 16)] if want.startswith('0x') else [a for a, n in names.items() if n == want]
    if not hits:
        print('\n== no', want)
    for a in hits:
        i = bisect.bisect_right(starts, a)
        e = starts[i] if i < len(starts) else a + 400
        print('\n==', hex(a), nm(a), e - a)
        R = {}
        for ad, _sz, m, o in md.disasm_lite(d[c.a2o(a):c.a2o(a) + min(e - a, 4000)], a):
            m = m.replace('.w', '')
            q = o.split(', ')
            if m == 'movw':
                R[q[0]] = int(q[1][1:], 0)
            elif m == 'movt' and q[0] in R:
                R[q[0]] = R[q[0]] & 0xffff | int(q[1][1:], 0) << 16
            elif m == 'add' and len(q) == 2 and q[1] == 'pc' and q[0] in R:
                R[q[0]] = (R[q[0]] + ad + 4) & 0xffffffff
                t = note(R[q[0]])
                if t:
                    print('  %x   %s = %s' % (ad, q[0], t))
            elif m in ('bl', 'blx', 'b') and o[0] == '#':
                t = int(o[1:], 16)
                if a <= t < e:
                    print('  %x %s %s' % (ad, m, o))
                else:
                    t = stub(t)
                    print('  %x %s %s' % (ad, m, t if t != '_objc_msgSend' else 'SEND'))
            elif m[0] == 'b' and m not in ('bic', 'bfi', 'bfc') or m[:2] in ('cb', 'cm', 'it') or m == 'tst':
                print('  %x %s %s' % (ad, m, o))