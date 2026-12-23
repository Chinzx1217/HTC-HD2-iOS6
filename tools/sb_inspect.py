#!/usr/bin/env python3
"""Inspect the embedded Sandbox/AppleMatch payload: sections and where the
kernel symbol addresses of the binding table are referenced."""
import re, struct, sys

def parse_inc(path):
    text = open(path, 'r', encoding='utf-8').read()
    mods = []
    for i in (0, 1):
        m = re.search(r'leo_sb_bytes_%d\[\] = \{(.*?)\};' % i, text, re.S)
        mods.append(bytes(int(x, 16) for x in re.findall(r'0x([0-9a-fA-F]{2})', m.group(1))))
    names = {int(n): s for n, s in re.findall(r'leo_sb_symbol_(\d+)\[\] __asm__\("([^"]+)"\)', text)}
    binds = [(int(n), int(v, 16)) for n, v in re.findall(r'\{leo_sb_symbol_(\d+),0x([0-9a-fA-F]+)U\}', text)]
    return text, mods, names, binds

def sections(b):
    ncmds = struct.unpack_from('<I', b, 16)[0]
    at = 28
    out = []
    extra = {}
    for _ in range(ncmds):
        cmd, size = struct.unpack_from('<II', b, at)
        if cmd == 1:
            segname = b[at+8:at+24].rstrip(b'\0').decode()
            vmaddr, vmsize, fileoff, filesize, maxp, initp, nsects, flags = struct.unpack_from('<8I', b, at+24)
            out.append(('SEG', segname, vmaddr, vmsize, fileoff, filesize, 0, 0, 0))
            for j in range(nsects):
                s = at + 56 + j*68
                sn = b[s:s+16].rstrip(b'\0').decode()
                addr, sz, off, align, reloff, nreloc, fl, r1, r2 = struct.unpack_from('<9I', b, s+32)
                out.append(('SEC', segname + ',' + sn, addr, sz, off, fl, reloff, nreloc, r1))
        else:
            extra[cmd] = b[at:at+size]
        at += size
    return out, extra

if __name__ == '__main__':
    text, mods, names, binds = parse_inc(sys.argv[1])
    print('bindings', len(binds), 'names', len(names))
    exp = {v: names[n] for n, v in binds}
    for i, b in enumerate(mods):
        print('== module', i, 'size', len(b), 'filetype', struct.unpack_from('<I', b, 12)[0],
              'flags %08x' % struct.unpack_from('<I', b, 24)[0])
        secs, extra = sections(b)
        for s in secs:
            print('  %s %-28s addr=%08x size=%06x off=%06x fl=%08x reloff=%x nreloc=%d r1=%d' % s)
        for c, raw in extra.items():
            print('  cmd 0x%x size %d: %s' % (c, len(raw), raw[8:8+72].hex()))
        base = secs[0][2]
        hits = {}
        for off in range(0, len(b) - 3):
            v = struct.unpack_from('<I', b, off)[0]
            if v in exp:
                sec = '?'
                for s in secs:
                    if s[0] == 'SEC' and s[2] <= base + off < s[2] + s[3]:
                        sec = s[1]
                hits.setdefault((sec, off % 4), []).append((off, v))
        used = set()
        for k, l in sorted(hits.items()):
            print('  word hits in', k, len(l))
            used.update(v for _, v in l)
        print('  distinct bound addresses seen as words:', len(used))
