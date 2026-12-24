"""sbdis.py REGEX   disassembles the methods of the phone's SpringBoard that match (reads search-smooth\ref\SpringBoard.bin only)."""
import ctypes, re, struct, sys, bisect
ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
from pathlib import Path
W = Path(__file__).resolve().parents[2]
FILE = str(W / 'search-smooth' / 'ref' / 'SpringBoard.bin')
want = sys.argv[1]
sys.argv = ['x', FILE]
sys.path[:0] = [str(W / 'bt-next')]
import btdis as b
u = lambda a: struct.unpack('<I', b.raw(a, 4))[0]
def s(a):
    o = next(o + a - v for v, z, o in b.segs if v <= a < v + z)
    return b.d[o:b.d.index(b'\0', o)].decode('latin1')
meth, names = [], {}
cl = next(x for x in b.sects if x[0] == '__objc_classlist')
for i in range(0, cl[2], 4):
    c = u(cl[1] + i); names[c] = s(u((u(c + 16) & ~3) + 16))
    for kind, k in (('-', c), ('+', u(c))):
        ml = u((u(k + 16) & ~3) + 20)
        if ml:
            for j in range(u(ml + 4)):
                sel, t, imp = struct.unpack('<3I', b.raw(ml + 8 + 12 * j, 12))
                meth.append((imp & ~1, '%s[%s %s]' % (kind, names[c], s(sel))))
meth.sort()
starts = sorted({m[0] for m in meth})
at = dict(meth)
def note(v):
    if v in b.imports: return b.imports[v]
    if v in at: return at[v]
    r = b.raw(v, 4)
    if len(r) < 4: return ''
    w = struct.unpack('<I', r)[0]
    if w in names: return 'class ' + names[w]
    sec = next((x[0] for x in b.sects if x[1] <= v < x[1] + x[2]), '')
    if sec == '__objc_selrefs': return '@selector(%s)' % s(w)
    if sec == '__cfstring': return 'CFSTR(%r)' % s(u(v + 8))
    if b.text(v): return repr(b.text(v))
    return b.known.get(v) or sec + ' ' + hex(v)
for a, n in meth:
    if not re.search(want, n): continue
    i = bisect.bisect_right(starts, a); end = min(starts[i] if i < len(starts) else a + 400, a + 2600)
    print('\n==', n, hex(a)); reg = {}
    for q in b.md.disasm(b.raw(a, end - a), a):
        o = q.op_str.split(', '); x = ''
        if q.mnemonic == 'movw': reg[o[0]] = int(o[1][1:], 0)
        elif q.mnemonic == 'movt': reg[o[0]] = reg.get(o[0], 0) & 0xffff | int(o[1][1:], 0) << 16
        elif q.mnemonic == 'add' and len(o) == 2 and o[1] == 'pc' and o[0] in reg:
            reg[o[0]] = reg[o[0]] + q.address + 4 & 0xffffffff; x = note(reg[o[0]])
        elif q.mnemonic in ('bl', 'blx', 'b.w') and o[-1][:1] == '#': x = note(int(o[-1][1:], 0))
        if q.mnemonic in ('movw', 'movt', 'nop'): continue
        print('%x %-6s %s%s' % (q.address, q.mnemonic, q.op_str, '   ; ' + x if x else ''))