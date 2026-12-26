"""testkernel.py IN OUT   for the emulator only: a finished zImage whose third leo-search identity (F3CCC140) becomes folderkeys\\made. No build.
Prints where the size constant stands; the movw with 22624 is changed too."""
import hashlib
import re
import struct
import sys
from pathlib import Path

ME = Path(__file__).resolve().parents[1]
W = ME.parent
ident = lambda p: (p / 'leo_search_identity.h').read_text()  # noqa: E731


def parts(h):
    return [bytes(int(x, 16) for x in re.search(n + r'\[\d+\]=\{([^}]*)\}', h)[1].split(',')) for n in ('leo_search_sha256', 'leo_search_cdhash')] + [
        int(re.search(r'BYTES (\d+)', h)[1])]


def movw(rd, v):
    return struct.pack('<HH', 0xF240 | v >> 12 & 15 | (v >> 11 & 1) << 10, (v >> 8 & 7) << 12 | rd << 8 | v & 255)


old, new = parts(ident(W / 'screenshot' / 'keyvib2' / 'out2')), parts(ident(ME / 'made'))
z = bytearray(Path(sys.argv[1]).read_bytes())
assert hashlib.sha256((ME / 'made' / 'leo-search.dylib').read_bytes()).digest() == new[0]
assert z.count(old[0]) == 1
i = z.find(old[0])
z[i:i + 32] = new[0]
# the cdhash is inlined: twenty eor.w #byte, the compiler swapped 9 and 10
ORDER = [0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 9, 11, 12, 13, 14, 15, 16, 17, 18, 19]
at, first = [], next(i for i in range(0, len(z) - 200, 2) if z[i + 2] == 0x4f and z[i + 1] == 0xf0 and z[i] & 0xf0 == 0x80 and z[i + 12] == 0x34 and z[i + 18] == 0xd8)
i = first
for k in ORDER:
    while not (z[i + 1] == 0xf0 and z[i] & 0xf0 == 0x80 and z[i + 3] & 0xf0 == 0):
        i += 2
    assert z[i + 2] == old[1][k], (hex(i), k)
    z[i + 2] = new[1][k]
    i += 4
print('cdhash at %x to %x' % (first, i))
n = 0
for rd in range(15):
    a = movw(rd, old[2])
    i = z.find(a)
    while i >= 0:
        if not i % 2 and first < i < first + 0x4000:      # the others are other numbers
            print('movw r%d, #%d at %x' % (rd, old[2], i))
            z[i:i + 4] = movw(rd, new[2])
            n += 1
        i = z.find(a, i + 1)
assert n == 1, n
Path(sys.argv[2]).write_bytes(z)
