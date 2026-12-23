#!/usr/bin/env python3
"""Map runtime addresses in a slid armv7 dyld shared cache to image + symbol.

Usage: symaddr.py <dyld_shared_cache_armv7> <slide-hex> [label=]addr-hex ...

For each address: subtract the slide, find the image whose header precedes it
(images sorted by load address), and print the nearest preceding exported
symbol of that image (LC_SYMTAB nlist entries with N_SECT). Local symbols are
stripped from the cache, so a function may be reported as the closest export
before it; the offset says how far. Static analysis only: the cache is read,
never executed.
"""
import bisect
import struct
import sys


def main(argv):
    cache, slide = argv[0], int(argv[1], 16)
    d = open(cache, 'rb').read()
    moff, mcnt, ioff, icnt = struct.unpack_from('<IIII', d, 16)
    maps = [struct.unpack_from('<QQQII', d, moff + 32 * i) for i in range(mcnt)]

    def a2o(a):
        for addr, size, fo, _, _ in maps:
            if addr <= a < addr + size:
                return fo + a - addr
        return None

    imgs = []
    for i in range(icnt):
        addr, _, _, po, _ = struct.unpack_from('<QQQII', d, ioff + 32 * i)
        imgs.append((addr, d[po:d.index(b'\0', po)].decode()))
    imgs.sort()
    starts = [a for a, _ in imgs]
    cache_syms = {}

    def syms_of(base):
        if base in cache_syms:
            return cache_syms[base]
        out = []
        hdr = a2o(base)
        if hdr is not None:
            ncmds = struct.unpack_from('<I', d, hdr + 16)[0]
            off = hdr + 28
            for _ in range(ncmds):
                cmd, size = struct.unpack_from('<II', d, off)
                if cmd == 2:  # LC_SYMTAB (offsets are cache file offsets)
                    so, ns, stro, _ = struct.unpack_from('<IIII', d, off + 8)
                    for k in range(ns):
                        strx, nt, _, _, val = struct.unpack_from('<IBBhI', d, so + 12 * k)
                        if (nt & 0x0E) == 0x0E and val:
                            name = d[stro + strx:d.index(b'\0', stro + strx)].decode('latin-1')
                            out.append((val & ~1, name))
                off += size
        out.sort()
        cache_syms[base] = out
        return out

    for tok in argv[2:]:
        label, a = tok.split('=') if '=' in tok else (tok, tok)
        va = int(a, 16) & ~1
        u = va - slide
        i = bisect.bisect_right(starts, u) - 1
        if i < 0 or a2o(u) is None:
            print('%-12s %08x  (not in the shared cache)' % (label, va))
            continue
        base, path = imgs[i]
        syms = syms_of(base)
        j = bisect.bisect_right([s for s, _ in syms], u) - 1
        name = '%s+0x%x' % (syms[j][1], u - syms[j][0]) if j >= 0 else '+0x%x' % (u - base)
        print('%-12s %08x  %s : %s' % (label, va, path.rsplit('/', 1)[-1], name))


if __name__ == '__main__':
    main(sys.argv[1:])
