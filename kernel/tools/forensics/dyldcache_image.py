#!/usr/bin/env python3
"""Static dump of one image from an armv7 dyld_shared_cache (v1): its
dependencies (LC_LOAD_DYLIB), exported symbol names, Objective-C/C strings
(__TEXT,__cstring and __objc_methname), segment layout.

Usage: dyldcache_image.py <cache> <image-path-suffix> <out-prefix>
Writes <out-prefix>.deps, .syms, .strings. Nothing is executed.
"""
import struct
import sys

LC_SEGMENT, LC_SYMTAB, LC_LOAD_DYLIB, LC_LOAD_WEAK_DYLIB, LC_REEXPORT_DYLIB = 0x1, 0x2, 0xC, 0x80000018, 0x8000001F


def main(cache, suffix, out):
    d = open(cache, "rb").read()
    moff, mcnt, ioff, icnt = struct.unpack_from("<IIII", d, 16)
    maps = [struct.unpack_from("<QQQII", d, moff + 32 * i) for i in range(mcnt)]

    def a2o(a):
        for addr, size, fo, _, _ in maps:
            if addr <= a < addr + size:
                return fo + a - addr
        raise KeyError(hex(a))

    img = None
    for i in range(icnt):
        addr, _, _, po, _ = struct.unpack_from("<QQQII", d, ioff + 32 * i)
        p = d[po:d.index(b"\0", po)]
        if p.endswith(suffix.encode()):
            img = (addr, p.decode())
            break
    if not img:
        raise SystemExit("image not found")
    hdr = a2o(img[0])
    _, _, _, _, ncmds, _, _ = struct.unpack_from("<IiiIIII", d, hdr)
    off = hdr + 28
    deps, segs, sects, symtab = [], [], [], None
    for _ in range(ncmds):
        cmd, size = struct.unpack_from("<II", d, off)
        if cmd in (LC_LOAD_DYLIB, LC_LOAD_WEAK_DYLIB, LC_REEXPORT_DYLIB):
            no = struct.unpack_from("<I", d, off + 8)[0]
            deps.append(d[off + no:off + size].split(b"\0")[0].decode())
        elif cmd == LC_SEGMENT:
            name = d[off + 8:off + 24].split(b"\0")[0].decode()
            vmaddr, vmsize, fileoff, filesize, _, _, nsects, _ = struct.unpack_from("<8I", d, off + 24)
            segs.append((name, vmaddr, vmsize))
            for k in range(nsects):
                so = off + 56 + 68 * k
                sname = d[so:so + 16].split(b"\0")[0].decode()
                saddr, ssize = struct.unpack_from("<II", d, so + 32)
                sects.append((name, sname, saddr, ssize))
        elif cmd == LC_SYMTAB:
            symtab = struct.unpack_from("<IIII", d, off + 8)
        off += size
    with open(out + ".deps", "w") as f:
        f.write(img[1] + "\n" + "\n".join(deps) + "\n")
    names = []
    if symtab:
        so, ns, stro, _ = symtab
        for k in range(ns):
            strx, ntype, sect, desc, value = struct.unpack_from("<IBBhI", d, so + 12 * k)
            if (ntype & 0x0E) == 0x0E and (ntype & 0x01):   # defined in a section, external
                names.append(d[stro + strx:d.index(b"\0", stro + strx)].decode("latin-1"))
    with open(out + ".syms", "w") as f:
        f.write("\n".join(sorted(set(names))) + "\n")
    strings = []
    for seg, sname, saddr, ssize in sects:
        if sname in ("__cstring", "__objc_methname", "__objc_classname", "__const") and seg == "__TEXT":
            try:
                blob = d[a2o(saddr):a2o(saddr) + ssize]
            except KeyError:
                continue
            strings += [s.decode("latin-1") for s in blob.split(b"\0") if len(s) >= 4 and all(32 <= c < 127 for c in s)]
    with open(out + ".strings", "w") as f:
        f.write("\n".join(strings) + "\n")
    print("%s: %d deps, %d exported symbols, %d strings, segments %s" % (
        img[1], len(deps), len(set(names)), len(strings), [(s[0], hex(s[2])) for s in segs]))


if __name__ == "__main__":
    if len(sys.argv) != 4:
        print(__doc__)
        sys.exit(2)
    main(*sys.argv[1:])
