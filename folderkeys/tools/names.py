"""names.py : addresses of SpringBoard and of the shared cache -> names, Objective-C methods included (Apple's cache hides them as <redacted>).
N = Names(main_base, slide); N(addr) -> 'UIKit:-[UIView setAlpha:]'. The method tables are kept in out/names.pkl after the first use."""
import bisect
import os
import pickle
import struct
import sys

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.path.dirname(HERE)
sys.path.insert(0, W + r'\tools')
sys.path.insert(0, W + r'\search-smooth\tools')
KEEP = HERE + r'\out\names.pkl'


def cache_names():
    import cachesym as cs
    pages = {}

    def rd(va, n):
        out = b''
        while n > 0:
            o = cs.at(va)
            if o is None:
                return out + bytes(n)
            p, i = o >> 16, o & 65535
            if p not in pages:
                pages[p] = cs.fork.read(p << 16, 65536)
            part = pages[p][i:i + n]
            if not part:
                return out + bytes(n)
            out, va, n = out + part, va + len(part), n - len(part)
        return out

    def w(va):
        return struct.unpack('<I', rd(va, 4))[0]

    def text(va):
        s = rd(va, 160)
        return s[:s.find(b'\0')].decode('latin1')

    rows = []

    def methods(ml, pre):
        if not ml:
            return
        es, n = struct.unpack('<2I', rd(ml, 8))
        es &= ~3
        if es != 12 or n > 5000:
            return
        d = rd(ml + 8, 12 * n)
        for i in range(n):
            a, _t, imp = struct.unpack_from('<3I', d, 12 * i)
            rows.append((imp & ~1, pre + ' ' + text(a) + ']'))

    for va, path in cs.images:
        name = path.split('/')[-1]
        off, tx, _st = cs.info(va)
        rows += [(tx[0], name + ':start')]
        rows += [(a, name + ':' + s) for a, s in cs.symbols(va) if s != '<redacted>']
        hdr = cs.fork.read(off, 0x3000)
        o = 28
        for _ in range(struct.unpack_from('<I', hdr, 16)[0]):
            c, z = struct.unpack_from('<II', hdr, o)
            if c == 1:
                for k in range(struct.unpack_from('<I', hdr, o + 48)[0]):
                    q = o + 56 + 68 * k
                    sect, (a, size) = hdr[q:q + 16].rstrip(b'\0'), struct.unpack_from('<2I', hdr, q + 32)
                    if sect in (b'__objc_classlist', b'__objc_catlist'):
                        for i in range(0, size, 4):
                            p = w(a + i)
                            if sect == b'__objc_catlist':
                                k_, im, cm = w(p), w(p + 8), w(p + 12)
                                methods(im, name + ':-[cat ' + text(k_))
                                methods(cm, name + ':+[cat ' + text(k_))
                                continue
                            for obj, sign in ((p, '-'), (w(p), '+')):
                                ro = w(obj + 16) & ~3
                                if ro:
                                    methods(w(ro + 20), '%s:%s[%s' % (name, sign, text(w(ro + 16))))
            o += z
    return sorted(set(rows))


def springboard():
    keep, sys.argv = sys.argv, ['', W + r'\search-smooth\ref\SpringBoard.bin', '1000']
    src = open(W + r'\search-smooth\ref\objc.py', encoding='utf-8').read().split("print('text'")[0]
    g = {}
    exec(compile(src, 'objc', 'exec'), g)
    sys.argv = keep
    return sorted(g['sym'].items()), g['T']


def kernel():
    from sb_relink import kernel_symbols
    return sorted((v & ~1, k) for k, v in kernel_symbols(os.environ.get('KERNEL') or HERE + r'\out\mach_kernel-B15a.sys').items())


class Names:
    def __init__(self, base, slide):
        self.base, self.slide = base, slide
        if not os.path.exists(KEEP):
            data = cache_names(), springboard()
            with open(KEEP, 'wb') as f:
                pickle.dump(data, f)
        with open(KEEP, 'rb') as f:
            self.c, (self.s, self.t) = pickle.load(f)
        self.ck, self.sk = [x[0] for x in self.c], [x[0] for x in self.s]

    def __call__(self, a):
        if a >= 0x80000000:
            return 'KERNEL'
        if a >= 0x30000000 - 0x4000000:
            i = bisect.bisect_right(self.ck, (a - self.slide) & ~1) - 1
            return self.c[i][1] if i >= 0 else '%x' % a
        if self.base <= a < self.base + 0x216000:
            i = bisect.bisect_right(self.sk, (a - self.base + self.t) & ~1) - 1
            return 'SB:' + self.s[i][1] if i >= 0 else 'SB'
        return 'own:%x' % (a & ~0xfff)


if __name__ == '__main__':
    n = Names(int(sys.argv[1], 16), int(sys.argv[2], 16))
    print(len(n.c), len(n.s))
    for x in sys.argv[3:]:
        print(x, n(int(x, 16)))
