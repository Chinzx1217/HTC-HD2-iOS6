#!/usr/bin/env python3
"""Look up exported symbols of one image in an armv7 dyld_shared_cache (v1)
and dump the bytes at each symbol, for static disassembly elsewhere.

Usage: dyldcache_sym.py <cache> <image-path-suffix> <out-dir> <symbol>...

For each symbol, writes <out-dir>/<symbol>.bin (64 bytes) and prints
address, file offset and Thumb flag. Nothing is executed.
"""
import os
import struct
import sys

LC_SYMTAB = 0x2
LC_SEGMENT = 0x1
N_ARM_THUMB_DEF = 0x0008


def main(argv):
    cache, suffix, outdir, syms = argv[1], argv[2].encode(), argv[3], argv[4:]
    data = open(cache, "rb").read()
    if not data.startswith(b"dyld_v1"):
        raise SystemExit("not a dyld_v1 cache")
    moff, mcnt, ioff, icnt = struct.unpack_from("<IIII", data, 16)
    maps = [struct.unpack_from("<QQQII", data, moff + 32 * i) for i in range(mcnt)]

    def a2o(addr):
        for a, size, fo, _, _ in maps:
            if a <= addr < a + size:
                return fo + addr - a
        raise KeyError(hex(addr))

    image = None
    for i in range(icnt):
        addr, _, _, path_off, _ = struct.unpack_from("<QQQII", data, ioff + 32 * i)
        path = data[path_off:data.index(b"\0", path_off)]
        if path.endswith(suffix):
            image = (addr, path)
            break
    if not image:
        raise SystemExit("image not found")
    hdr = a2o(image[0])
    magic, _, _, _, ncmds, _, _ = struct.unpack_from("<IiiIIII", data, hdr)
    if magic != 0xFEEDFACE:
        raise SystemExit("bad mach header")
    off, symtab = hdr + 28, None
    for _ in range(ncmds):
        cmd, size = struct.unpack_from("<II", data, off)
        if cmd == LC_SYMTAB:
            symtab = struct.unpack_from("<IIII", data, off + 8)
        off += size
    symoff, nsyms, stroff, _ = symtab
    want = set(syms)
    os.makedirs(outdir, exist_ok=True)
    print("image", image[1].decode(), hex(image[0]))
    for k in range(nsyms):
        strx, ntype, sect, desc, value = struct.unpack_from("<IBBhI", data, symoff + 12 * k)
        name = data[stroff + strx:data.index(b"\0", stroff + strx)].decode("latin-1")
        if name in want and value:
            fo = a2o(value)
            thumb = bool(desc & N_ARM_THUMB_DEF)
            open(os.path.join(outdir, name + ".bin"), "wb").write(data[fo:fo + 64])
            print("%-45s addr %#x file %#x %s" % (name, value, fo, "thumb" if thumb else "arm"))
            want.discard(name)
    for name in sorted(want):
        print("%-45s NOT FOUND" % name)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
