"""dis.py classes IMAGE TEXT | methods IMAGE CLASS | dis IMAGE CLASS SELECTOR | at HEXADDR BYTES [arm] | strings IMAGE TEXT
Reads Apple's code in the phone's own cache (a private copy, pctool\\out\\cache.bin, deleted at the end). For finding out formats only."""
import mmap
import os
import re
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, W + r'\wifi-panel\tools')
import disasm  # noqa: E402
import dyldcache as dc  # noqa: E402

COPY = W + r'\pctool\out\cache.bin'


class C(dc.Cache):
    def __init__(self):
        if not os.path.exists(COPY):
            data = dc.hfs.Volume(W + r'\release-pack\card\ios6\ROOTFS.HFS').read_file(dc.CACHE_PATH)
            with open(COPY, 'wb') as f:
                f.write(data)
        f = open(COPY, 'rb')
        self.d = d = M(f.fileno(), 0, access=mmap.ACCESS_READ)
        s = dc.struct
        moff, mcnt, ioff, icnt = s.unpack_from('<IIII', d, 16)
        self.maps = [s.unpack_from('<QQQII', d, moff + 32 * i) for i in range(mcnt)]
        self.images = []
        for i in range(icnt):
            addr, _, _, po, _ = s.unpack_from('<QQQII', d, ioff + 32 * i)
            self.images.append((d[po:d.index(b'\0', po)].decode(), addr))


class M(mmap.mmap):
    def index(self, what, start=0):
        n = self.find(what, start)
        if n < 0:
            raise ValueError
        return n


def show(c, start, end, thumb):
    code = c.d[c.a2o(start):c.a2o(start) + end - start]
    with tempfile.TemporaryDirectory() as td:
        s, o = td + r'\x.s', td + r'\x.o'
        with open(s, 'w') as f:
            f.write('.syntax unified\n.text\n%s\n.globl _f\n_f:\n.byte %s\n' % ('.thumb\n.thumb_func _f' if thumb else '.arm', ','.join(map(str, code))))
        subprocess.run([disasm.LLVM + r'\clang.exe', '-target', 'armv7-apple-ios6.0', '-c', s, '-o', o], check=True)
        dis = subprocess.run([disasm.LLVM + r'\llvm-objdump.exe', '-d', '--no-show-raw-insn'] + (['--triple=thumbv7-apple-ios6.0'] if thumb else []) + [o], capture_output=True, text=True).stdout
    val = {}
    for line in dis.splitlines():
        m = re.match(r'^\s*([0-9a-f]+):\s+(\S+)\s*(.*)$', line)
        if not m:
            continue
        a, op, args, note = start + int(m[1], 16), m[2], m[3], ''
        regs, imm = re.findall(r'\b(r\d+|ip|lr|sp)\b', args), re.search(r'#(-?0x[0-9a-f]+|-?\d+)', args)
        if op.startswith('movw') and regs and imm:
            val[regs[0]] = int(imm[1], 0) & 0xFFFF
        elif op.startswith('movt') and regs and imm:
            val[regs[0]] = val.get(regs[0], 0) & 0xFFFF | (int(imm[1], 0) & 0xFFFF) << 16
        elif op.startswith('add') and re.search(r'\bpc\b', args) and regs and regs[0] in val:
            x = (val.pop(regs[0]) + a + (4 if thumb else 8)) & 0xFFFFFFFF
            note = '   ; %08x %s' % (x, disasm.describe(c, x))
        elif op in ('bl', 'blx', 'b.w', 'b') and '0x' in args:
            t = re.search(r'0x([0-9a-f]+)', args)
            note = '   ; -> %08x' % (start + int(t[1], 16))
        print('%08x: %-8s %s%s' % (a, op, args, note))


def main():
    sys.stdout.reconfigure(errors='replace')
    a, c = sys.argv[1:], C()
    if a[0] == 'at':
        return show(c, int(a[1], 16), int(a[1], 16) + int(a[2], 0), 'arm' not in a[3:])
    if a[0] == 'images':
        return print('\n'.join('%08x %s' % (x, n) for n, x in c.images if a[1].lower() in n.lower()))
    _n, base = c.find(a[1])
    if a[0] == 'strings':
        for _seg, sect, addr, size in c.macho(base)[0]:
            if sect in ('__cstring', '__objc_methname', '__ustring', '__oslogstring'):
                o = c.a2o(addr)
                for s in c.d[o:o + size].split(b'\0'):
                    if a[2].lower().encode() in s.lower():
                        print(sect, s.decode('latin-1'))
        return
    cl = c.classes(base)
    if a[0] == 'classes':
        print('\n'.join(n for n in cl if a[2].lower() in n.lower()))
    elif a[0] == 'methods':
        i = c.class_info(cl[a[2]])
        for k in ('class_methods', 'instance_methods'):
            for m in i[k]:
                print('+-'[k[0] == 'i'], m)
    elif a[0] == 'dis':
        i = c.class_info(cl[a[2]])
        imps = sorted({m[2] & ~1 for x in cl.values() for k in ('instance_methods', 'class_methods') for m in c.class_info(x)[k]} | {v & ~1 for v, _t in c.exports(base).values()})
        for m in i['instance_methods'] + i['class_methods']:
            if m[0] == a[3]:
                start = m[2] & ~1
                show(c, start, min([x for x in imps if x > start][:1] + [start + int(a[4], 0) if len(a) > 4 else start + 6000]), m[2] & 1)


main()
