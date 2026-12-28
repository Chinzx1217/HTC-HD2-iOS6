"""dis.py FILE x TEXT        places in the code that load the address of a C string or CFString that begins with TEXT
dis.py FILE d ADDR [N]     listing of N instructions from ADDR, with strings, imports and call targets
dis.py FILE c ADDR         places that call ADDR
Reads a thin 32 bit Mach-O of our own card image; nothing is written. Small on purpose: one search takes about a second."""
import ctypes
import re
import struct
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
raw = open(sys.argv[1], 'rb').read()
sec, at, sym, ind = [], 28, None, None
for _ in range(struct.unpack_from('<I', raw, 16)[0]):
    c, z = struct.unpack_from('<II', raw, at)
    if c == 1:
        for i in range(struct.unpack_from('<I', raw, at + 48)[0]):
            s = at + 56 + 68 * i
            sec.append((raw[s:s + 16].rstrip(b'\0').decode(), *struct.unpack_from('<IIIIIIIII', raw, s + 32)))
    elif c == 2:
        sym = struct.unpack_from('<IIII', raw, at + 8)
    elif c == 11:
        ind = struct.unpack_from('<I', raw, at + 56)[0]
    at += z
text = next(s for s in sec if s[0] == '__text')
cfs = next((s for s in sec if s[0] == '__cfstring'), None)
imports = {}
for n, a, s, f, _, _, _, fl, r1, r2 in sec:
    if fl & 0xff in (6, 7, 8):
        w = r2 if fl & 0xff == 8 else 4
        for i in range(s // w):
            k = struct.unpack_from('<I', raw, ind + 4 * (r1 + i))[0]
            if k < 0x40000000:
                p = sym[2] + struct.unpack_from('<I', raw, sym[0] + 12 * k)[0]
                imports[a + i * w] = raw[p:raw.index(b'\0', p)].decode('latin1')


def off(va):
    for n, a, s, f, *_ in sec:
        if a <= va < a + s and f:
            return va - a + f
    return None


def word(va):
    o = off(va)
    return struct.unpack_from('<I', raw, o)[0] if o is not None else 0


def string(va):
    o = off(va)
    if o is None:
        return None
    t = raw[o:raw.find(b'\0', o, o + 300)]
    return t.decode('latin1') if len(t) > 1 and all(32 <= x < 127 or x in (9, 10) for x in t) else None


def describe(va):
    if va in imports:
        return imports[va]
    if cfs and cfs[1] <= va < cfs[1] + cfs[2]:
        return 'CFSTR ' + repr(string(word(va + 8)))
    t = string(va)
    if t:
        return repr(t)
    w = word(va)
    return '-> ' + (imports.get(w) or repr(string(w))) if w and (w in imports or string(w)) else ''


def imm(h1, h2):
    return (h1 & 15) << 12 | (h1 >> 10 & 1) << 11 | (h2 >> 12 & 7) << 8 | h2 & 255


mode = sys.argv[2]
code = raw[text[3]:text[3] + text[2]]
if mode == 'x':
    want = set()
    for m in re.finditer(b'\0' + re.escape(sys.argv[3].encode()), raw):
        for n, a, s, f, *_ in sec:
            if f and f <= m.start() + 1 < f + s:
                want.add(a + m.start() + 1 - f)
    if cfs:
        want |= {a for a in range(cfs[1], cfs[1] + cfs[2], 16) if word(a + 8) in want}
    # movw rd / movt rd close together, then add rd, pc
    for m in re.finditer(rb'[\x40-\x4f][\xf2\xf6].[\x00-\x7f]', code, re.S):
        p = m.start()
        if p & 1:
            continue
        h1, h2 = struct.unpack_from('<HH', code, p)
        rd, lo, q = h2 >> 8 & 15, imm(h1, h2), p + 4
        hi = None
        while q < min(len(code) - 4, p + 60):
            a, b = struct.unpack_from('<HH', code, q)
            if a & 0xfbf0 == 0xf2c0 and b >> 8 & 15 == rd and hi is None:
                hi = imm(a, b)
                q += 4
                continue
            if hi is not None and a & 0xff78 == 0x4478 and (a & 7 | a >> 4 & 8) == rd:
                v = ((hi << 16 | lo) + text[1] + q + 4) & 0xffffffff
                if v in want:
                    print('%x loads %x %s' % (text[1] + q, v, describe(v)[:100]))
                break
            q += 4 if a >> 11 in (29, 30, 31) else 2
elif mode == 'c':
    want = int(sys.argv[3], 16) & ~1
    for m in re.finditer(rb'.[\xf0-\xf7].[\x80-\xff]', code, re.S):
        p = m.start()
        if p & 1:
            continue
        h1, h2 = struct.unpack_from('<HH', code, p)
        s, j1, j2 = h1 >> 10 & 1, h2 >> 13 & 1, h2 >> 11 & 1
        v = (s << 24 | (1 ^ j1 ^ s) << 23 | (1 ^ j2 ^ s) << 22 | (h1 & 0x3ff) << 12 | (h2 & 0x7ff) << 1) - (s << 25)
        if (text[1] + p + 4 + v) & 0xffffffff == want:
            print('%x' % (text[1] + p))
else:
    from capstone import CS_ARCH_ARM, CS_MODE_THUMB, Cs
    a, n = int(sys.argv[3], 16) & ~1, int(sys.argv[4]) if len(sys.argv) > 4 else 80
    reg = {}
    for q in Cs(CS_ARCH_ARM, CS_MODE_THUMB).disasm(raw[off(a):off(a) + n * 4], a, n):
        o, x = q.op_str.split(', '), ''
        if q.mnemonic == 'movw':
            reg[o[0]] = int(o[1][1:], 0)
        elif q.mnemonic == 'movt':
            reg[o[0]] = reg.get(o[0], 0) & 0xffff | int(o[1][1:], 0) << 16
        elif q.mnemonic == 'add' and o[-1] == 'pc' and o[0] in reg:
            reg[o[0]] = (reg[o[0]] + q.address + 4) & 0xffffffff
            x = '%x %s' % (reg[o[0]], describe(reg[o[0]]))
        elif q.mnemonic in ('bl', 'blx', 'b.w') and o[0].startswith('#'):
            x = imports.get(int(o[0][1:], 16), '')
        print('%x %s %s%s' % (q.address, q.mnemonic, q.op_str, '   ; ' + x if x else ''))
