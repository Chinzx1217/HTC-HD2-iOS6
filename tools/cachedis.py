"""Disassemble functions of the shared cache by name.
  cachedis.py IMAGE SYMBOL...        full listing
  cachedis.py IMAGE --list PATTERN   symbol names matching PATTERN
  cachedis.py IMAGE --who SYMBOL...  functions of IMAGE that call SYMBOL (direct bl/blx, stubs resolved)
IMAGE = last path component, for example IOKit."""
import bisect
import re
import struct
import sys

from capstone import CS_ARCH_ARM, CS_MODE_ARM, CS_MODE_THUMB, Cs

import cachesym as cs

T, A = Cs(CS_ARCH_ARM, CS_MODE_THUMB), Cs(CS_ARCH_ARM, CS_MODE_ARM)
image = [i for i in cs.images if i[1].split('/')[-1] == sys.argv[1]][0]
syms = cs.symbols(image[0])
text = cs.info(image[0])[1]
allsyms = {}


def owner(va):
    for v, name in cs.images:
        t = cs.info(v)[1]
        if t[0] <= va < t[0] + t[1]:
            if v not in allsyms:
                allsyms[v] = cs.symbols(v)
            s = allsyms[v]
            i = bisect.bisect_right(s, (va & ~1, '~~')) - 1
            if i >= 0:
                d = (va & ~1) - s[i][0]
                return s[i][1] + ('+0x%x' % d if d else '')
    return ''


def word(va):
    o = cs.at(va)
    return struct.unpack('<I', cs.fork.read(o, 4))[0] if o is not None else 0


def text_at(va):
    o = cs.at(va)
    if o is None:
        return None
    d = cs.fork.read(o, 160)
    t = d[:d.find(b'\0')]
    return t.decode('latin1') if len(t) > 1 and all(32 <= x < 127 or x == 10 for x in t) else None


memo = {}


def target(va):
    """Name behind a call target; follows one ARM PIC stub."""
    if va in memo:
        return memo[va]
    i = bisect.bisect_left(syms, (va & ~1, ''))
    name = syms[i][1] if i < len(syms) and syms[i][0] == va & ~1 else None
    if not name:
        b = cs.fork.read(cs.at(va), 16)
        if b[:12] == bytes.fromhex('04c09fe50cc08fe000f09ce5'):
            name = owner(word((va + 12 + struct.unpack_from('<I', b, 12)[0]) & 0xffffffff))
    memo[va] = name or 'sub_%x' % va
    return memo[va]


def describe(va):
    t = text_at(va)
    if t:
        return repr(t)
    w = word(va)
    t = text_at(w) if w else None
    if t:
        return '-> ' + repr(t)
    w2 = word(va + 8)
    t = text_at(w2) if w2 else None
    if t:
        return '@' + repr(t)
    return owner(w) if w and cs.at(w) is not None else ''


def listing(name, quiet=False):
    i = [k for k, s in enumerate(syms) if s[1] == name][0]
    start = syms[i][0]
    k = i + 1
    while k < len(syms) and syms[k][0] == start:
        k += 1
    end = min(syms[k][0] if k < len(syms) else start + 0x400, start + 0x1800)
    if not quiet:
        print('== %s %x-%x' % (name, start, end))
    code, reg, pc = cs.fork.read(cs.at(start), end - start), {}, start
    while pc < end:
        last = pc
        for q in T.disasm(code[pc - start:], pc):
            pc, x, ops = q.address + q.size, '', q.op_str.split(', ')
            if q.mnemonic == 'movw':
                reg[ops[0]] = int(ops[1][1:], 0)
            elif q.mnemonic == 'movt':
                reg[ops[0]] = reg.get(ops[0], 0) & 0xffff | int(ops[1][1:], 0) << 16
            elif q.mnemonic == 'add' and ops[-1] == 'pc' and ops[0] in reg:
                reg[ops[0]] = (reg[ops[0]] + q.address + 4) & 0xffffffff
                x = hex(reg[ops[0]]) + ' ' + describe(reg[ops[0]])
            elif q.mnemonic in ('bl', 'blx', 'b.w') and ops[0].startswith('#'):
                x = target(int(ops[0][1:], 16))
            print('%x %s %s%s' % (q.address, q.mnemonic, q.op_str, '   ; ' + x if x else ''))
        if pc == last:
            pc += 2


if sys.argv[2] == '--list':
    for v, n in syms:
        if re.search(sys.argv[3], n, re.I):
            print('%x %s' % (v, n))
elif sys.argv[2] == '--who':
    want = set(sys.argv[3:])
    code = cs.fork.read(cs.at(text[0]), text[1])
    for p in range(0, len(code) - 4, 2):
        h1, h2 = struct.unpack_from('<HH', code, p)
        if h1 & 0xF800 != 0xF000 or h2 & 0xC000 != 0xC000:
            continue
        s, j1, j2 = h1 >> 10 & 1, h2 >> 13 & 1, h2 >> 11 & 1
        v = s << 24 | (1 ^ j1 ^ s) << 23 | (1 ^ j2 ^ s) << 22 | (h1 & 0x3ff) << 12 | (h2 & 0x7ff) << 1
        v -= (s << 25)
        pc = text[0] + p + 4
        t = (pc + v) & 0xffffffff if h2 & 0x1000 else ((pc & ~3) + v) & 0xfffffffc
        if text[0] <= t < text[0] + text[1] and target(t) in want:
            i = bisect.bisect_right(syms, (text[0] + p, '~~')) - 1
            print('%x %s+0x%x calls %s' % (text[0] + p, syms[i][1], text[0] + p - syms[i][0], target(t)))
else:
    for name in sys.argv[2:]:
        listing(name)
