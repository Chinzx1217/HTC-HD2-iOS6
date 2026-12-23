#!/usr/bin/env python3
"""Disassemble one Objective-C method out of the iOS 6 cache (research aid).

  disasm.py ROOTFS.HFS <image-suffix> <Class> <selector> [maxbytes]

Thumb-2 code; annotates movw/movt + add pc address formations with the
selector / string / class / ivar they point at. Needs NDK clang + llvm-objdump.
"""
import os
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dyldcache  # noqa: E402

LLVM = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin'


def describe(cache, addr):
    out = []
    try:
        p = cache.u32(addr)
    except KeyError:
        return ''
    for cand, label in ((p, '->'), (addr, '=')):
        try:
            s = cache.cstr(cand)
            if 1 < len(s) < 80 and all(32 <= ord(c) < 127 for c in s):
                out.append('%s "%s"' % (label, s))
        except KeyError:
            pass
    try:  # cfstring {isa, flags, chars, len}
        s = cache.cstr(cache.u32(addr + 8))
        if cache.u32(addr + 4) in (0x7c8, 0x7d0) and len(s) < 80:
            out.append('@"%s"' % s)
    except KeyError:
        pass
    try:  # classref -> class -> ro -> name
        s = cache.cstr(cache.u32((cache.u32(p + 16) & ~3) + 16))
        if s.isidentifier():
            out.append('class %s' % s)
    except (KeyError, ValueError):
        pass
    if p < 0x1000:
        out.append('ivar offset %d' % p)
    return ' '.join(out)


def main(argv):
    cache = dyldcache.Cache(argv[1])
    _, base = cache.find(argv[2])
    info = cache.class_info(cache.classes(base)[argv[3]])
    rows = [m for m in info['instance_methods'] + info['class_methods'] if m[0] == argv[4]]
    imp = rows[0][2]
    start = imp & ~1
    later = sorted(a & ~1 for a in (v for v, _ in cache.exports(base).values()) if a & ~1 > start)
    allimps = sorted(m[2] & ~1 for c in cache.classes(base).values() for k in ('instance_methods', 'class_methods')
                     for m in cache.class_info(c)[k] if m[2] & ~1 > start)
    end = min(later[:1] + allimps[:1] + [start + 4096])
    if len(argv) > 5:
        end = start + int(argv[5], 0)
    code = cache.d[cache.a2o(start):cache.a2o(start) + end - start]
    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, 'x.s')
        o = os.path.join(td, 'x.o')
        open(s, 'w').write('.syntax unified\n.text\n%s\n.globl _f\n_f:\n.byte %s\n' % (
            '.thumb\n.thumb_func _f' if imp & 1 else '.arm', ','.join(map(str, code))))
        subprocess.run([LLVM + r'\clang.exe', '-target', 'armv7-apple-ios6.0', '-c', s, '-o', o], check=True)
        dis = subprocess.run([LLVM + r'\llvm-objdump.exe', '-d', '--no-show-raw-insn'] + (['--triple=thumbv7-apple-ios6.0'] if imp & 1 else []) + [o], capture_output=True, text=True).stdout
    lo, hi = {}, {}
    for line in dis.splitlines():
        m = re.match(r'^\s*([0-9a-f]+):\s+(\S+)\s*(.*)$', line)
        if not m:
            continue
        addr, op, args = start + int(m.group(1), 16), m.group(2), m.group(3)
        note = ''
        regs = re.findall(r'\b(r\d+|ip|lr|sp)\b', args)
        imm = re.search(r'#(-?0x[0-9a-f]+|-?\d+)', args)
        if op.startswith('movw') and regs and imm:
            lo[regs[0]] = int(imm.group(1), 0) & 0xFFFF
            hi.pop(regs[0], None)
        elif op.startswith('movt') and regs and imm:
            hi[regs[0]] = int(imm.group(1), 0) & 0xFFFF
        elif op.startswith('add') and regs and re.search(r'\bpc\b', args) and regs[0] in lo:
            val = (((hi.get(regs[0], 0) << 16) | lo[regs[0]]) + addr + 4) & 0xFFFFFFFF
            note = '   ; %08x %s' % (val, describe(cache, val))
            lo.pop(regs[0], None)
        print('%08x: %-8s %s%s' % (addr, op, args, note))


if __name__ == '__main__':
    main(sys.argv)
