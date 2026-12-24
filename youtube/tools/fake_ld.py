"""Stands in for the linker while FFmpeg's configure asks "does this function exist?". Yes only if every symbol the test program leaves open
is exported by the phone's own libSystem (tools\\exports.txt, made by: fake_ld.py --list). Nothing is linked."""
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
LIST = os.path.join(os.path.dirname(HERE), 'out', 'exports.txt')

if sys.argv[1:] == ['--list']:
    sys.dont_write_bytecode = True
    sys.path.insert(0, os.path.join(HERE, '..', '..', 'wifi-panel', 'tools'))
    import build as wb
    wb.LIBS[1:] = []
    exports, _ = wb.load_index()
    with open(LIST, 'w', newline='\n') as f:
        f.write('\n'.join(sorted(exports)) + '\n')
    print(len(exports), 'symbols')
    sys.exit()


def undefined(path):
    d = open(path, 'rb').read()
    if d[:4] != b'\xce\xfa\xed\xfe':
        sys.exit('%s: not an armv7 Mach-O object' % path)
    at = 28
    for _ in range(struct.unpack_from('<I', d, 16)[0]):
        cmd, size = struct.unpack_from('<II', d, at)
        if cmd == 2:
            so, n, st, _ss = struct.unpack_from('<4I', d, at + 8)
            for i in range(n):
                ix, typ, _sect, _desc, _v = struct.unpack_from('<IBBHI', d, so + 12 * i)
                if typ & 0x0F == 1:
                    yield d[st + ix:d.index(b'\0', st + ix)].decode()
        at += size


args, out, objects = sys.argv[1:], 'a.out', []
if '-v' in args or '--version' in args:
    print('fake ld for configure')
    sys.exit()
i = 0
while i < len(args):
    if args[i] == '-o':
        out = args[i + 1]
        i += 1
    elif args[i].endswith('.o'):
        objects.append(args[i])
    i += 1
have = set(open(LIST).read().split())
missing = sorted({s for o in objects for s in undefined(o)} - have)
if missing:
    sys.exit('not on the phone: ' + ' '.join(missing))
open(out, 'wb').close()
