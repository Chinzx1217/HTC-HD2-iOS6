#!/usr/bin/env python3
"""Static cross-reference finder for one image of an armv7 dyld_shared_cache.

1. Wraps the image's __TEXT in a minimal ELF32 (real VM address, exported
   symbols, $t mapping symbol) so `llvm-objdump --triple=thumbv7` can
   disassemble it.
2. Resolves Thumb-2 `movw/movt rX` + `add rX, pc` address formation and
   `bl/blx` targets, and reports which functions reference the given strings
   or symbols.

Usage: dyldcache_xref.py <cache> <image-suffix> <workdir> <needle>...
A needle is a C string (matched exactly in __cstring) or an exported symbol
name. Output: for each needle, referencing addresses and the nearest
preceding exported symbol. Nothing is executed.
"""
import os
import re
import struct
import subprocess
import sys


def load(cache, suffix):
    d = open(cache, "rb").read()
    moff, mcnt, ioff, icnt = struct.unpack_from("<IIII", d, 16)
    maps = [struct.unpack_from("<QQQII", d, moff + 32 * i) for i in range(mcnt)]

    def a2o(a):
        for addr, size, fo, _, _ in maps:
            if addr <= a < addr + size:
                return fo + a - addr
        raise KeyError(hex(a))

    for i in range(icnt):
        addr, _, _, po, _ = struct.unpack_from("<QQQII", d, ioff + 32 * i)
        if d[po:d.index(b"\0", po)].endswith(suffix.encode()):
            base = addr
            break
    else:
        raise SystemExit("image not found")
    hdr = a2o(base)
    ncmds = struct.unpack_from("<I", d, hdr + 16)[0]
    off, segs, sects, symtab = hdr + 28, {}, [], None
    for _ in range(ncmds):
        cmd, size = struct.unpack_from("<II", d, off)
        if cmd == 1:
            name = d[off + 8:off + 24].split(b"\0")[0].decode()
            vmaddr, vmsize = struct.unpack_from("<II", d, off + 24)
            segs[name] = (vmaddr, vmsize)
            nsects = struct.unpack_from("<I", d, off + 48)[0]
            for k in range(nsects):
                so = off + 56 + 68 * k
                sects.append((d[so:so + 16].split(b"\0")[0].decode(), d[so + 16:so + 32].split(b"\0")[0].decode(),
                              *struct.unpack_from("<II", d, so + 32)))
        elif cmd == 2:
            symtab = struct.unpack_from("<IIII", d, off + 8)
        off += size
    syms = {}
    so, ns, stro, _ = symtab
    for k in range(ns):
        strx, ntype, sect, desc, value = struct.unpack_from("<IBBhI", d, so + 12 * k)
        if (ntype & 0x0E) == 0x0E and value:
            syms[d[stro + strx:d.index(b"\0", stro + strx)].decode("latin-1")] = (value, bool(desc & 0x8))
    return d, a2o, segs, sects, syms


def write_elf(path, text_addr, text, syms):
    strtab = b"\0"
    entries = [struct.pack("<IIIBBH", 0, 0, 0, 0, 0, 0)]
    name_off = len(strtab); strtab += b"$t\0"
    entries.append(struct.pack("<IIIBBH", name_off, text_addr, 0, 0, 0, 1))          # local mapping symbol
    nlocal = len(entries)
    for name, (val, thumb) in sorted(syms.items(), key=lambda x: x[1][0]):
        if text_addr <= val < text_addr + len(text):
            no = len(strtab); strtab += name.encode() + b"\0"
            entries.append(struct.pack("<IIIBBH", no, val | (1 if thumb else 0), 0, (1 << 4) | 2, 0, 1))
    symtab = b"".join(entries)
    shstr = b"\0.text\0.symtab\0.strtab\0.shstrtab\0"
    ehsize, shentsize = 52, 40
    text_off = ehsize
    sym_off = text_off + len(text)
    str_off = sym_off + len(symtab)
    shs_off = str_off + len(strtab)
    sh_off = (shs_off + len(shstr) + 3) & ~3
    sh = [b"\0" * 40,
          struct.pack("<10I", 1, 1, 6, text_addr, text_off, len(text), 0, 0, 4, 0),
          struct.pack("<10I", 7, 2, 0, 0, sym_off, len(symtab), 3, nlocal, 4, 16),
          struct.pack("<10I", 15, 3, 0, 0, str_off, len(strtab), 0, 0, 1, 0),
          struct.pack("<10I", 23, 3, 0, 0, shs_off, len(shstr), 0, 0, 1, 0)]
    eh = b"\x7fELF" + bytes([1, 1, 1, 0]) + bytes(8)
    eh += struct.pack("<HHIIIIIHHHHHH", 2, 40, 1, text_addr, 0, sh_off, 0x05000000, ehsize, 0, 0, shentsize, len(sh), 4)
    blob = eh + text + symtab + strtab + shstr
    blob += b"\0" * (sh_off - len(blob)) + b"".join(sh)
    open(path, "wb").write(blob)


def main(cache, suffix, work, needles):
    os.makedirs(work, exist_ok=True)
    d, a2o, segs, sects, syms = load(cache, suffix)
    taddr, tsize = segs["__TEXT"]
    text = d[a2o(taddr):a2o(taddr) + tsize]
    elf = os.path.join(work, "image.elf")
    write_elf(elf, taddr, text, syms)
    dis = os.path.join(work, "image.dis")
    if not os.path.exists(dis):
        out = subprocess.run(["xcrun", "llvm-objdump", "-d", "--triple=thumbv7", "--no-show-raw-insn", elf],
                             capture_output=True, text=True).stdout
        open(dis, "w").write(out)
    # string addresses
    targets = {}
    for seg, sname, saddr, ssize in sects:
        if sname == "__cstring":
            blob = d[a2o(saddr):a2o(saddr) + ssize]
            pos = 0
            for s in blob.split(b"\0"):
                targets.setdefault(s.decode("latin-1"), saddr + pos)
                pos += len(s) + 1
    want = {}
    for n in needles:
        if n in syms:
            want[syms[n][0]] = n
        elif n in targets:
            want[targets[n]] = '"%s"' % n
        else:
            i = text.find(n.encode() + b"\0")
            if i >= 0 and (i == 0 or text[i - 1] == 0):
                want[taddr + i] = '"%s"' % n
            else:
                print("needle not found:", n)
    func_starts = sorted((v[0], k) for k, v in syms.items() if taddr <= v[0] < taddr + tsize)
    import bisect
    starts = [a for a, _ in func_starts]

    def owner(a):
        i = bisect.bisect_right(starts, a) - 1
        return "%s+0x%x" % (func_starts[i][1], a - func_starts[i][0]) if i >= 0 else hex(a)

    lo, hi, hits, nform = {}, {}, {}, 0
    line_re = re.compile(r"^\s*([0-9a-f]+):\s+(\S+)\s*(.*)$")
    for line in open(dis):
        m = line_re.match(line)
        if not m:
            continue
        addr, op, args = int(m.group(1), 16), m.group(2), m.group(3)
        regs = re.findall(r"\b(r\d+|ip|lr)\b", args)
        imm = re.search(r"#(-?0x[0-9a-f]+|-?\d+)", args)
        if op.startswith("movw") and regs and imm:
            lo[regs[0]] = int(imm.group(1), 0) & 0xFFFF; hi.pop(regs[0], None)
        elif op.startswith("movt") and regs and imm:
            hi[regs[0]] = int(imm.group(1), 0) & 0xFFFF
        elif op.startswith("add") and regs and re.search(r"\bpc\b", args) and regs[0] in lo:
            r = regs[0]
            val = (((hi.get(r, 0) << 16) | lo[r]) + addr + 4) & 0xFFFFFFFF
            nform += 1
            if val in want:
                hits.setdefault(want[val], []).append(addr)
            lo.pop(r, None); hi.pop(r, None)
        bl = re.search(r"\b(bl|blx)\b\s+0x([0-9a-f]+)", line)
        if bl and int(bl.group(2), 16) in want:
            hits.setdefault(want[int(bl.group(2), 16)], []).append(addr)
    print("resolved pc-relative address formations:", nform)
    for n in needles:
        key = n if n in syms else '"%s"' % n
        print("%s:" % key)
        for a in hits.get(key, []):
            print("    %08x in %s" % (a, owner(a)))


if __name__ == "__main__":
    if len(sys.argv) < 5:
        print(__doc__)
        sys.exit(2)
    main(sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4:])
