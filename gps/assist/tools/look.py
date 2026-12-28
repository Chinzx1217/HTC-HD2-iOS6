"""look.py FILE s REGEX   strings of a Mach-O that match, with their address
look.py FILE i REGEX   imported names
look.py FILE n REGEX   defined symbol names with their address
look.py FILE l         linked libraries
Reads only."""
import ctypes
import re
import struct
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
raw = open(sys.argv[1], 'rb').read()
assert struct.unpack_from('<I', raw)[0] == 0xfeedface
segs, at, sym, libs = [], 28, None, []
for _ in range(struct.unpack_from('<I', raw, 16)[0]):
    c, z = struct.unpack_from('<II', raw, at)
    if c == 1:
        for i in range(struct.unpack_from('<I', raw, at + 48)[0]):
            s = at + 56 + 68 * i
            segs.append((raw[s:s + 16].rstrip(b'\0').decode(), *struct.unpack_from('<III', raw, s + 32)))
    elif c == 2:
        sym = struct.unpack_from('<IIII', raw, at + 8)
    elif c & 0x7fffffff in (12, 0x18, 0x1f):
        o = at + struct.unpack_from('<I', raw, at + 8)[0]
        libs.append(raw[o:raw.index(b'\0', o)].decode())
    at += z


def va(o):
    for n, a, s, f in segs:
        if f and f <= o < f + s:
            return a + o - f, n
    return 0, '?'


mode = sys.argv[2]
if mode == 'l':
    print('\n'.join(libs))
elif mode == 's':
    want = re.compile(sys.argv[3].encode(), re.I)
    for m in re.finditer(rb'[\x20-\x7e\n\t]{4,}', raw):
        if want.search(m.group()):
            a, n = va(m.start())
            print('%x %s %s' % (a, n, m.group().decode().replace('\n', '\\n')[:400]))
else:
    want = re.compile(sys.argv[3], re.I)
    for i in range(sym[1]):
        x, t, _s, _d, v = struct.unpack_from('<IBBHI', raw, sym[0] + 12 * i)
        name = raw[sym[2] + x:raw.index(b'\0', sym[2] + x)].decode('latin1')
        und = t & 0x0e == 0
        if not t & 0xe0 and (und if mode == 'i' else not und) and want.search(name):
            print('%x %s' % (v, name))
