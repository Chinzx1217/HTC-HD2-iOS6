"""um.py PROGRAM ADDRESS [WORDS]     memory of a program in emulator 5 (page tables read through the monitor). Reads only.
um.py PROGRAM tls MAP.txt         the connections of leo-tls.dylib"""
import re
import struct
import sys

import prof
from prof import symbols, KERNEL


class Prog:
    def __init__(self, name, q=None):
        import hd2
        self.q = q or hd2.Qmp(4455)
        self.sym = {n: a for a, n in symbols(KERNEL)}
        p = self.kernel(self.sym['_allproc'])[0]
        while p:
            w = self.kernel(p, 24)
            comm = struct.pack('<5I', *self.kernel(p + 396, 5)).split(b'\0')[0].decode('latin-1')
            if comm == name:
                break
            p = w[0]
        if not p:
            sys.exit('no such program')
        self.pid, task = w[2], w[3]
        if self.kernel(task + 512)[0] != p:                  # proc->task
            task = next(x for x in w if x > 0x80000000 and (self.kernel(x + 512) or [0])[0] == p)
        self.l1 = self.kernel(self.kernel(self.kernel(task + 24)[0] + 44)[0])[0]
        self.tlb = {}

    def dump(self, how, a, n):
        t = self.q.hmp('%s /%dxw 0x%x' % (how, n, a))
        return [int(x, 16) for x in re.findall(r'(?<=[ :])0x([0-9a-f]{8})', t)]

    def kernel(self, a, n=1):
        return self.dump('x', a, n)

    def phys(self, va):
        page = va & ~0xfff
        if page not in self.tlb:
            e = self.dump('xp', (self.l1 & ~0x3fff) + (va >> 20) * 4, 1)[0]
            if e & 3 == 1:
                f = self.dump('xp', (e & ~0x3ff) + ((va >> 12) & 255) * 4, 1)[0]
                self.tlb[page] = (f & ~0xfff) if f & 2 else None
            else:
                self.tlb[page] = (e & ~0xfffff) + (va & 0xff000) if e & 3 == 2 else None
        p = self.tlb[page]
        return None if p is None else p + (va & 0xfff)

    def words(self, va, n=1):
        out = []
        while n:
            k = min(n, (0x1000 - (va & 0xfff)) // 4)
            p = self.phys(va)
            out += [None] * k if p is None else self.dump('xp', p, k)
            va, n = va + 4 * k, n - k
        return out

    def text(self, va, n=64):
        w = self.words(va & ~3, n // 4)
        return struct.pack('<%dI' % len(w), *[x or 0 for x in w])[va & 3:].split(b'\0')[0].decode('latin-1')

    def image(self, want):
        infos = getattr(self, 'infos', None) or self.words(0x2fe00000)      # not used
        raise NotImplementedError


if __name__ == '__main__':
    m = Prog(sys.argv[1])
    a, n = int(sys.argv[2], 16), int(sys.argv[3]) if len(sys.argv) > 3 else 16
    w = m.words(a, n)
    for i in range(0, n, 8):
        print('%08x ' % (a + 4 * i), ' '.join('--------' if x is None else '%08x' % x for x in w[i:i + 8]))
