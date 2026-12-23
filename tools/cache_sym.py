#!/usr/bin/env python3
"""Symbolicate user addresses against the dyld shared cache inside ROOTFS.HFS.
usage: cache_sym.py ROOTFS.HFS SLIDE_HEX ADDR_HEX...   (addresses as seen live)
Assumes the cache file is stored contiguously in the HFS image."""
import mmap, struct, sys

def main():
    path, slide = sys.argv[1], int(sys.argv[2], 16)
    f = open(path, 'rb')
    m = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
    base = m.find(b'dyld_v1   armv7\0')
    while base >= 0 and base % 4096:
        base = m.find(b'dyld_v1   armv7\0', base + 1)
    assert base >= 0, 'cache not found'
    mo, mc, io, ic = struct.unpack_from('<4I', m, base + 16)
    maps = [struct.unpack_from('<QQQII', m, base + mo + i * 32) for i in range(mc)]
    def off(addr):
        for a, sz, fo, _, _ in maps:
            if a <= addr < a + sz:
                return base + fo + (addr - a)
        return None
    imgs = []
    for i in range(ic):
        a, _, _, po, _ = struct.unpack_from('<QQQII', m, base + io + i * 32)
        e = m.find(b'\0', base + po)
        imgs.append((a, m[base + po:e].decode()))
    imgs.sort()
    for arg in sys.argv[3:]:
        addr = (int(arg, 16) & ~1) - slide
        img = None
        for a, p in imgs:
            if a <= addr:
                img = (a, p)
        best = (None, '?')
        h = off(img[0])
        ncmds = struct.unpack_from('<I', m, h + 16)[0]
        at = h + 28
        for _ in range(ncmds):
            cmd, size = struct.unpack_from('<II', m, at)
            if cmd == 2:
                so, ns, st, ss = struct.unpack_from('<4I', m, at + 8)
                for k in range(ns):
                    strx, typ, sect, desc, val = struct.unpack_from('<IBBHI', m, base + so + k * 12)
                    if typ & 0xe0 or (typ & 0xe) != 0xe:
                        continue
                    if val <= addr and (best[0] is None or val > best[0]):
                        e = m.find(b'\0', base + st + strx)
                        best = (val, m[base + st + strx:e].decode('latin-1'))
            at += size
        print('%s  %s  %s + 0x%x' % (arg, img[1].split('/')[-1], best[1], addr - (best[0] or addr)))

main()
