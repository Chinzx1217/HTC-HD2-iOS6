#!/usr/bin/env python3
"""Re-bind the embedded Sandbox/AppleMatch payload to a freshly linked kernel.

The payload (security/leo_photos_sandbox_payload.inc) is two prelinked kexts
whose pointer slots hold absolute addresses of 141 kernel symbols of the
author's own link.  A kernel built with another toolchain has other addresses,
so leo_sb_generated_bindings_match() fails and bsd_init panics with
"Leo Photos native policy bootstrap incomplete 13".

  sb_relink.py check  <payload.inc> <mach_kernel>   exit 0 if bindings match
  sb_relink.py relink <payload.inc> <mach_kernel>   rewrite the .inc in place

relink patches every aligned pointer word that equals an old bound address,
then rewrites the expected table and the two module SHA-256 seals.  Sizes do
not change, so one more kernel link reaches a fixed point (verify with check).
"""
import hashlib, re, struct, sys

N_ARM_THUMB_DEF = 0x0008

def kernel_symbols(path):
    b = open(path, 'rb').read()
    assert struct.unpack_from('<I', b, 0)[0] == 0xfeedface, 'not a 32-bit Mach-O'
    ncmds = struct.unpack_from('<I', b, 16)[0]
    at = 28
    syms = {}
    for _ in range(ncmds):
        cmd, size = struct.unpack_from('<II', b, at)
        if cmd == 2:
            symoff, nsyms, stroff, strsize = struct.unpack_from('<4I', b, at + 8)
            for i in range(nsyms):
                strx, typ, sect, desc, value = struct.unpack_from('<IBBHI', b, symoff + i * 12)
                if typ & 0xe0 or (typ & 0x0e) != 0x0e:      # stabs / not N_SECT
                    continue
                end = b.index(b'\0', stroff + strx)
                name = b[stroff + strx:end].decode('latin-1')
                if desc & N_ARM_THUMB_DEF:
                    value |= 1
                syms[name] = value
        at += size
    return syms

def parse(text):
    mods = []
    for i in (0, 1):
        m = re.search(r'(leo_sb_bytes_%d\[\] = \{\n)(.*?)(\};)' % i, text, re.S)
        mods.append(bytearray(int(x, 16) for x in re.findall(r'0x([0-9a-fA-F]{2})', m.group(2))))
    names = {int(n): s for n, s in re.findall(r'leo_sb_symbol_(\d+)\[\] __asm__\("([^"]+)"\)', text)}
    binds = [(int(n), int(v, 16)) for n, v in re.findall(r'\{leo_sb_symbol_(\d+),0x([0-9a-fA-F]+)U\}', text)]
    return mods, names, binds

def fmt_bytes(b):
    lines = []
    for i in range(0, len(b), 32):
        lines.append(','.join('0x%02x' % x for x in b[i:i + 32]) + ',')
    return '\n'.join(lines) + '\n'

def main():
    mode, inc, kernel = sys.argv[1:4]
    text = open(inc, 'r', encoding='utf-8', newline='').read()
    mods, names, binds = parse(text)
    syms = kernel_symbols(kernel)
    remap, missing, moved = {}, [], 0
    for n, old in binds:
        new = syms.get(names[n])
        if new is None:
            missing.append(names[n]); continue
        if (old & 1) != (new & 1):
            print('note: %s changes ARM/Thumb state (%08x -> %08x)' % (names[n], old, new))
        if old in remap and remap[old] != new:
            sys.exit('two symbols shared old address %08x but now differ' % old)
        remap[old] = new
        moved += old != new
    if missing:
        sys.exit('kernel lacks bound symbols: ' + ' '.join(missing))
    print('bindings: %d, moved: %d' % (len(binds), moved))
    if mode == 'check':
        sys.exit(1 if moved else 0)
    if not moved:
        print('already bound to this kernel'); return
    for i, b in enumerate(mods):
        patched = 0
        linkedit = len(b) - 4096                       # last segment, never mapped pointers
        stray = []
        for off in range(0, linkedit, 4):
            v = struct.unpack_from('<I', b, off)[0]
            if v in remap:
                struct.pack_into('<I', b, off, remap[v]); patched += 1
        print('module %d: %d pointer words patched' % (i, patched))
        m = re.search(r'(leo_sb_bytes_%d\[\] = \{\n)(.*?)(\};)' % i, text, re.S)
        text = text[:m.start(2)] + fmt_bytes(b) + text[m.start(3):]
    for n, old in binds:
        a = '{leo_sb_symbol_%d,0x%08xU}' % (n, old)
        assert text.count(a) == 1, a
        text = text.replace(a, '{leo_sb_symbol_%d,0x%08xU}' % (n, remap[old]))
    m = re.search(r'(leo_sb_generated_module_sha256\[2\]\[32\] = \{\n)(.*?)(\};)', text, re.S)
    rows = ''.join('{' + ','.join('0x%02x' % x for x in hashlib.sha256(bytes(b)).digest()) + '},\n' for b in mods)
    text = text[:m.start(2)] + rows + text[m.start(3):]
    open(inc, 'w', encoding='utf-8', newline='').write(text)
    print('rewrote', inc)

if __name__ == '__main__':
    main()
