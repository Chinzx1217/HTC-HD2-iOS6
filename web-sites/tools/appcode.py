"""dis.py BINARY methods REGEX | dis ADDR [N]     Thumb-2 code of an armv7 app (not encrypted), with selectors, strings and stubs named"""
import re
import struct
import sys

import capstone
from capstone import arm

d = open(sys.argv[1], 'rb').read()
segs, sects, off = [], {}, 28
sym = ind = None
for _ in range(struct.unpack_from('<I', d, 16)[0]):
    cmd, size = struct.unpack_from('<II', d, off)
    if cmd == 1:
        va, vs, fo, fs = struct.unpack_from('<4I', d, off + 24)
        segs.append((va, vs, fo, fs))
        for k in range(struct.unpack_from('<I', d, off + 48)[0]):
            o = off + 56 + 68 * k
            sects[d[o:o + 16].split(b'\0')[0].decode()] = struct.unpack_from('<9I', d, o + 32)
    elif cmd == 2:
        sym = struct.unpack_from('<4I', d, off + 8)
    elif cmd == 11:
        ind = struct.unpack_from('<2I', d, off + 56)
    off += size


def a2o(a):
    for va, vs, fo, fs in segs:
        if va <= a < va + fs:
            return fo + a - va
    return None


def u32(a):
    o = a2o(a)
    return struct.unpack_from('<I', d, o)[0] if o is not None else 0


def cstr(a):
    o = a2o(a)
    return d[o:d.index(b'\0', o)].decode('latin-1') if o else '?'


def symname(i):
    s = struct.unpack_from('<I', d, sym[0] + 12 * i)[0]
    return d[sym[2] + s:d.index(b'\0', sym[2] + s)].decode()


names = {}
for n, (addr, size, *_r) in sects.items():
    kind, r1, r2 = sects[n][6] & 255, sects[n][7], sects[n][8]
    if kind in (6, 7, 8):
        step = r2 if kind == 8 else 4
        for i in range(size // step):
            x = struct.unpack_from('<I', d, ind[0] + 4 * (r1 + i))[0]
            if x < sym[1]:
                names[addr + i * step] = symname(x)


def name(a):
    a &= ~1 if a & 1 and (a & ~1) in names else ~0
    if a in names:
        return names[a]
    for n, x in sects.items():
        if x[0] <= a < x[0] + x[1]:
            if n in ('__cstring', '__objc_methname'):
                return repr(cstr(a))
            if n == '__objc_selrefs':
                return '@sel ' + cstr(u32(a))
            if n == '__cfstring':
                return '@' + repr(cstr(u32(a + 8)))
            if n in ('__objc_classrefs', '__objc_superrefs'):
                c = u32(a)
                return 'class ' + (cstr(u32((u32(c + 16) & ~3) + 16)) if c else 'imported')
            return n
    return ''


def methods():
    a, n = sects['__objc_classlist'][:2]
    for i in range(n // 4):
        c = u32(a + 4 * i)
        for q, sign in ((c, '-'), (u32(c), '+')):
            ro = u32(q + 16) & ~3
            m = u32(ro + 20)
            for k in range(u32(m + 4) if m else 0):
                s, _t, imp = (u32(m + 8 + 12 * k + 4 * j) for j in range(3))
                yield '%s[%s %s]' % (sign, cstr(u32(ro + 16)), cstr(s)), imp


if sys.argv[2] == 'methods':
    for n, imp in methods():
        if re.search(sys.argv[3], n):
            print('%08x %s' % (imp, n))
else:
    imps = {i & ~1: n for n, i in methods()}
    at = int(sys.argv[3], 16) & ~1
    md = capstone.Cs(capstone.CS_ARCH_ARM, capstone.CS_MODE_THUMB)
    md.detail, md.skipdata = True, True
    reg = {}
    for i in md.disasm(d[a2o(at):a2o(at) + 8000], at):
        if i.address != at and i.address in imps:
            break
        note = ''
        if i.id:
            o = i.operands
            if i.mnemonic.startswith('movw') and len(o) == 2:
                reg[o[0].reg] = o[1].imm
            elif i.mnemonic.startswith('movt'):
                reg[o[0].reg] = reg.get(o[0].reg, 0) & 0xffff | o[1].imm << 16
            elif i.mnemonic == 'add' and len(o) == 2 and o[1].type == arm.ARM_OP_REG and o[1].reg == arm.ARM_REG_PC and o[0].reg in reg:
                reg[o[0].reg] = reg[o[0].reg] + i.address + 4 & 0xffffffff
                note = name(reg[o[0].reg])
            elif i.mnemonic in ('bl', 'blx') and o[0].type == arm.ARM_OP_IMM:
                note = names.get(o[0].imm) or imps.get(o[0].imm & ~1, '')
        print('%08x %-8s %-30s %s' % (i.address, i.mnemonic, i.op_str, '; ' + note if note else ''))
        if len(sys.argv) > 4 and i.address - at > int(sys.argv[4]):
            break
