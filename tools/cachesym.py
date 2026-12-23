"""Symbolicate shared-cache addresses: cachesym.py SLIDE_HEX ADDR_HEX...
Reads the cache in place from RUN55 ROOTFS.HFS; includes the cache's local symbols."""
import bisect
import struct
import sys
from pathlib import Path

WORK = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(WORK / 'wifi-panel' / 'tools'))
import hfs  # noqa: E402

vol = hfs.Volume(str(WORK.parent / 'RUN55' / 'BOOT' / 'ios6' / 'ROOTFS.HFS'))
fork = vol.data_fork(vol.lookup('/System/Library/Caches/com.apple.dyld/dyld_shared_cache_armv7'))
head = fork.read(0, 0x68)
mo, mc, io, ic = struct.unpack_from('<4I', head, 16)
maps = [struct.unpack_from('<QQQ', fork.read(mo + 32 * i, 24)) for i in range(mc)]
lso, lsz = struct.unpack_from('<QQ', head, 0x48) if mo > 0x48 else (0, 0)


def at(va):
    for v, s, f in maps:
        if v <= va < v + s:
            return va - v + f
    return None


def cstr(off):
    d = fork.read(off, 400)
    return d[:d.index(b'\0')].decode('latin1')


images = []
table = fork.read(io, ic * 32)
for i in range(ic):
    va, _m, _i, po, _p = struct.unpack_from('<QQQII', table, 32 * i)
    images.append((va, cstr(po)))
local = {}
if lso:
    nlo, nlc, sto, sts, eo, ec = struct.unpack('<6I', fork.read(lso, 24))
    ent = fork.read(lso + eo, ec * 12)
    for i in range(ec):
        d, start, count = struct.unpack_from('<III', ent, 12 * i)
        local[d] = (start, count)


def info(va):
    off = at(va)
    hdr = fork.read(off, 0x2000)
    n = struct.unpack_from('<I', hdr, 16)[0]
    o, text, symtab = 28, None, None
    for _ in range(n):
        c, z = struct.unpack_from('<II', hdr, o)
        if c == 1 and hdr[o + 8:o + 14] == b'__TEXT':
            text = struct.unpack_from('<II', hdr, o + 24)
        if c == 2:
            symtab = struct.unpack_from('<4I', hdr, o + 8)
        o += z
    return off, text, symtab


def symbols(va):
    off, _t, st = info(va)
    out = []

    def scan(nl, cnt, strs, size):
        raw, s = fork.read(nl, cnt * 12), fork.read(strs, size)
        for i in range(cnt):
            x, t, _se, _de, v = struct.unpack_from('<IBBHI', raw, 12 * i)
            if t & 0xE0 == 0 and t & 0x0E == 0x0E and x < len(s):
                out.append((v & ~1, s[x:s.index(b'\0', x)].decode('latin1')))
    scan(st[0], st[1], st[2], st[3])
    if off in local:
        a, c = local[off]
        scan(lso + nlo + 12 * a, c, lso + sto, sts)
    return sorted(out)


if __name__ == '__main__':
    slide = int(sys.argv[1], 16)
    spans = []
    for va, name in images:
        t = info(va)[1]
        spans.append((t[0], t[0] + t[1], va, name))
    cache = {}
    for a in sys.argv[2:]:
        for one in a.split(','):
            u = (int(one, 16) - slide) & ~1
            hit = [s for s in spans if s[0] <= u < s[1]]
            if not hit:
                print(one, '?')
                continue
            _a, _b, va, name = hit[0]
            if va not in cache:
                cache[va] = symbols(va)
            syms = cache[va]
            i = bisect.bisect_right(syms, (u, '~~')) - 1
            print(one, hex(u), name.split('/')[-1], '%s+0x%x' % (syms[i][1], u - syms[i][0]) if i >= 0 else '?')
