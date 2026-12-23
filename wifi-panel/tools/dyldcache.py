#!/usr/bin/env python3
"""iOS 6 armv7 dyld_shared_cache reader: the phone's own cache is our "SDK".

The cache is read in place out of ROOTFS.HFS (never extracted to disk).

CLI (IMAGE = path to ROOTFS.HFS):
  dyldcache.py IMAGE index OUT.json.gz     exports per install name + every
                                           Objective-C selector in the cache
  dyldcache.py IMAGE images [substr]
  dyldcache.py IMAGE class <image-suffix> <ClassName>   methods, IMPs, ivars
  dyldcache.py IMAGE bytes <hexaddr> <len> OUT.bin       raw bytes at a VM address
  dyldcache.py IMAGE strings <image-suffix> <substr>     C strings of one image
"""
import gzip
import json
import struct
import sys
import os

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hfs  # noqa: E402

CACHE_PATH = '/System/Library/Caches/com.apple.dyld/dyld_shared_cache_armv7'


class Cache:
    def __init__(self, rootfs):
        self.d = d = hfs.Volume(rootfs).read_file(CACHE_PATH)
        if not d.startswith(b'dyld_v1   armv7'):
            raise ValueError('not an armv7 dyld cache')
        moff, mcnt, ioff, icnt = struct.unpack_from('<IIII', d, 16)
        self.maps = [struct.unpack_from('<QQQII', d, moff + 32 * i) for i in range(mcnt)]
        self.images = []
        for i in range(icnt):
            addr, _, _, po, _ = struct.unpack_from('<QQQII', d, ioff + 32 * i)
            self.images.append((d[po:d.index(b'\0', po)].decode(), addr))

    def a2o(self, a):
        for addr, size, fo, _, _ in self.maps:
            if addr <= a < addr + size:
                return fo + a - addr
        raise KeyError(hex(a))

    def cstr(self, addr):
        o = self.a2o(addr)
        return self.d[o:self.d.index(b'\0', o)].decode('latin-1')

    def u32(self, addr):
        return struct.unpack_from('<I', self.d, self.a2o(addr))[0]

    def find(self, suffix):
        hits = [(n, a) for n, a in self.images if n.endswith(suffix)]
        if len(hits) != 1:
            raise KeyError('%s: %d images match' % (suffix, len(hits)))
        return hits[0]

    def macho(self, base):
        d, hdr = self.d, self.a2o(base)
        ncmds = struct.unpack_from('<I', d, hdr + 16)[0]
        off, sects, symtab, dylibs = hdr + 28, [], None, []
        for _ in range(ncmds):
            cmd, size = struct.unpack_from('<II', d, off)
            if cmd == 1:
                for k in range(struct.unpack_from('<I', d, off + 48)[0]):
                    so = off + 56 + 68 * k
                    sects.append((d[so + 16:so + 32].split(b'\0')[0].decode(), d[so:so + 16].split(b'\0')[0].decode(),
                                  *struct.unpack_from('<II', d, so + 32)))
            elif cmd == 2:
                symtab = struct.unpack_from('<IIII', d, off + 8)
            elif cmd in (0xC, 0x8000001F, 0x80000018):      # LOAD / REEXPORT / LOAD_WEAK
                no = struct.unpack_from('<I', d, off + 8)[0]
                dylibs.append((cmd, d[off + no:d.index(b'\0', off + no)].decode()))
            off += size
        return sects, symtab, dylibs

    def exports(self, base):
        d = self.d
        _, symtab, _ = self.macho(base)
        so, ns, stro, _ = symtab
        out = {}
        for k in range(ns):
            strx, ntype, _sect, desc, value = struct.unpack_from('<IBBhI', d, so + 12 * k)
            if ntype & 0xE0 or not ntype & 1 or (ntype & 0x0E) != 0x0E:   # no stabs, external, defined in a section
                continue
            name = d[stro + strx:d.index(b'\0', stro + strx)].decode('latin-1')
            out[name] = (value, bool(desc & 8))
        return out

    def selectors(self):
        out = set()
        for _name, base in self.images:
            for seg, sect, addr, size in self.macho(base)[0]:
                if sect == '__objc_methname':
                    o = self.a2o(addr)
                    out.update(s.decode('latin-1') for s in self.d[o:o + size].split(b'\0') if s)
        return out

    # ---- Objective-C metadata (objc2, 32-bit) -----------------------------
    def classes(self, base):
        out = {}
        for seg, sect, addr, size in self.macho(base)[0]:
            if sect == '__objc_classlist':
                for i in range(size // 4):
                    cls = self.u32(addr + 4 * i)
                    ro = self.u32(cls + 16) & ~3
                    out[self.cstr(self.u32(ro + 16))] = cls
        return out

    def methods(self, list_addr):
        if not list_addr:
            return []
        entsize, count = struct.unpack_from('<II', self.d, self.a2o(list_addr))
        entsize &= ~3
        rows = []
        for i in range(count):
            name, types, imp = struct.unpack_from('<III', self.d, self.a2o(list_addr + 8 + entsize * i))
            rows.append((self.cstr(name), self.cstr(types), imp))
        return rows

    def class_info(self, cls):
        isa, sup = self.u32(cls), self.u32(cls + 4)
        ro = self.u32(cls + 16) & ~3
        _flags, start, size = struct.unpack_from('<III', self.d, self.a2o(ro))
        ivars = []
        iv = self.u32(ro + 28)
        if iv:
            entsize, count = struct.unpack_from('<II', self.d, self.a2o(iv))
            for i in range(count):
                offp, name, typ, _al, sz = struct.unpack_from('<5I', self.d, self.a2o(iv + 8 + entsize * i))
                ivars.append((self.cstr(name), self.cstr(typ), self.u32(offp) if offp else None, sz))
        meta_ro = self.u32(isa + 16) & ~3
        sup_name = None
        if sup:
            try:
                sup_name = self.cstr(self.u32((self.u32(sup + 16) & ~3) + 16))
            except KeyError:
                pass
        return dict(name=self.cstr(self.u32(ro + 16)), superclass=sup_name, instance_start=start, instance_size=size,
                    instance_methods=self.methods(self.u32(ro + 20)), class_methods=self.methods(self.u32(meta_ro + 20)),
                    ivars=ivars)


def build_index(cache):
    """exports per install name; libSystem gets the union of its re-exports."""
    by_name = dict(cache.images)
    per = {}
    for name, base in cache.images:
        per[name] = sorted(cache.exports(base))
    umbrella = {}
    for name, base in cache.images:
        reexports = [n for c, n in cache.macho(base)[2] if c == 0x8000001F and n in by_name]
        if reexports:
            umbrella[name] = reexports
    return dict(source=CACHE_PATH, images=per, reexports=umbrella, selectors=sorted(cache.selectors()))


def main(argv):
    if len(argv) < 3:
        raise SystemExit(__doc__)
    cache = Cache(argv[1])
    cmd = argv[2]
    if cmd == 'index':
        idx = build_index(cache)
        with gzip.open(argv[3], 'wt', encoding='utf-8', compresslevel=9) as f:
            json.dump(idx, f, separators=(',', ':'))
        print('images', len(idx['images']), 'exports', sum(map(len, idx['images'].values())), 'selectors', len(idx['selectors']))
    elif cmd == 'images':
        for name, base in cache.images:
            if len(argv) < 4 or argv[3] in name:
                print('%08x %s' % (base, name))
    elif cmd == 'class':
        name, base = cache.find(argv[3])
        info = cache.class_info(cache.classes(base)[argv[4]])
        print('@interface %s : %s  (ivars start %d, instance size %d)' % (info['name'], info['superclass'], info['instance_start'], info['instance_size']))
        for n, t, off, sz in info['ivars']:
            print('  ivar %-36s %-28s offset %s size %d' % (n, t, off, sz))
        for kind, key in (('+', 'class_methods'), ('-', 'instance_methods')):
            for n, t, imp in sorted(info[key]):
                print('  %s %-64s %08x %s' % (kind, n, imp, t))
    elif cmd == 'bytes':
        o = cache.a2o(int(argv[3], 16))
        open(argv[5], 'wb').write(cache.d[o:o + int(argv[4], 0)])
    elif cmd == 'strings':
        name, base = cache.find(argv[3])
        for seg, sect, addr, size in cache.macho(base)[0]:
            if sect in ('__cstring', '__objc_methname'):
                o = cache.a2o(addr)
                for s in cache.d[o:o + size].split(b'\0'):
                    if argv[4].encode() in s:
                        print(sect, s.decode('latin-1'))
    else:
        raise SystemExit(__doc__)


if __name__ == '__main__':
    main(sys.argv)
