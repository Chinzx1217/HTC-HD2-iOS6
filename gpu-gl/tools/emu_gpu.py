#!/usr/bin/env python3
"""The kernel's command builder on the emulator's GPU model, against the pictures of our own CPU drawing.

  pm4_test write DIR ; emu_gpu.py DIR [--backend soft|gl] [--only N] [--trace FILE] [--port N]

No iOS and no CPU: QEMU runs with "-accel qtest", this script writes memory and GPU registers. The GPU's memory table is on, with
the same address layout as in the kernel. Checked for every list: the four targets, the textures, rows' padding, the memory between
the pages the GPU was given (nothing may be written there), page faults and the fence.
A model is not the chip: a pass here says that the programs and registers mean what we think the documents say.
"""
import argparse
import base64
import os
import socket
import struct
import subprocess
import sys
import threading
import zlib

W = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
LOCK = os.path.join(W, 'out', 'EMU.lock')
GPU = 0xA0000000
VA, RING_VA, FENCE_VA, CMD_VA, VTX_VA = 0x01000000, 0x01000000, 0x01008000, 0x01010000, 0x01100000    # as in hd2gl_pm4.h
RING, FENCE, CMD, VTX, PT = 0x03000000, 0x03008000, 0x03010000, 0x03100000, 0x03400000               # where they are in memory
CMD_BYTES, VTX_BYTES = 0x80000, 0x200000
# width, height, bytes per pixel, bytes per row, offset: the table in pm4_test.c; TARGET = those drawn into
SHAPE = [(320, 480, 4, 1280, 0), (45, 77, 4, 256, 0), (200, 230, 4, 896, 4096), (64, 64, 4, 256, 0), (37, 21, 4, 256, 0),
         (50, 33, 1, 64, 0), (40, 40, 2, 128, 0), (31, 65, 2, 64, 0), (20, 20, 2, 64, 0), (320, 480, 4, 1280, 0), (80, 120, 4, 384, 0)]
TARGET = {0: 'a', 1: 'b', 2: 'c', 3: 'd', 9: 'e'}


class Machine:
    def __init__(self, a):
        srv = socket.socket()
        srv.bind(('127.0.0.1', a.port))
        srv.listen(1)
        srv.settimeout(60)
        exe = os.path.join(W, 'qemu', 'bin', 'qemu-system-arm.exe')
        env = dict(os.environ)
        env['PATH'] = os.path.dirname(exe) + r';E:\Tools\msys64\ucrt64\bin;' + env['PATH']
        if a.trace:
            env['ADRENO_TRACE'] = os.path.abspath(a.trace)
        self.log = open(os.path.join(a.dir, 'qemu.out'), 'wb')
        boot = os.path.join(a.dir, 'nothing.bin')                # the machine wants something to start; no CPU runs it
        open(boot, 'wb').write(bytes(4096))
        self.p = subprocess.Popen(
            [exe, '-M', 'htcleo', '-bios', boot, '-accel', 'qtest', '-qtest', 'tcp:127.0.0.1:%d' % a.port, '-qtest-log', 'none', '-display', 'none',
             '-monitor', 'none', '-serial', 'none', '-nic', 'none', '-audiodev', 'none,id=snd0', '-global', 'msm-modem.audiodev=snd0',
             '-global', 'msm-adreno.backend=' + a.backend, '-L', os.path.join(W, 'qemu', 'bin', 'pc-bios')],
            stdout=self.log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, env=env, creationflags=0x08000000 | 0x4000)
        try:
            self.s, _ = srv.accept()
        except socket.timeout:
            self.close()
            raise SystemExit('QEMU did not connect: see %s' % self.log.name)
        self.s.settimeout(120)
        self.timer = threading.Timer(a.limit, self.p.kill)
        self.timer.daemon = True
        self.timer.start()
        self.f = self.s.makefile('rb')

    def close(self):
        self.p.kill()
        self.p.wait()
        self.log.close()

    def do(self, line):
        self.s.sendall(line.encode() + b'\n')
        while True:
            r = self.f.readline().decode()
            if not r:
                raise SystemExit('QEMU is gone: see %s' % self.log.name)
            if r.startswith('IRQ'):
                continue
            assert r.startswith('OK'), (line[:80], r)
            return r[2:].strip()

    def write(self, at, data):
        if data:
            self.do('b64write 0x%x 0x%x %s' % (at, len(data), base64.b64encode(data).decode()))

    def read(self, at, n):
        d = base64.b64decode(self.do('b64read 0x%x 0x%x' % (at, n)))
        assert len(d) == n
        return d

    def reg(self, r, v=None):
        if v is None:
            return int(self.do('readl 0x%x' % (GPU + r * 4)), 16)
        self.do('writel 0x%x 0x%x' % (GPU + r * 4, v))


class Test:
    def __init__(self, m, d):
        self.m, self.dir = m, d
        size = struct.unpack('<%dI' % (2 * len(SHAPE)), self.file('surfaces'))
        self.surface = list(zip(size[0::2], size[1::2]))
        for (va, n), (w, h, px, stride, offset) in zip(self.surface, SHAPE):
            assert n == offset + stride * h, 'SHAPE is not the table of pm4_test.c'
        table = bytearray(self.file('pte'))
        for va, pa, n in ((RING_VA, RING, 0x9000), (CMD_VA, CMD, CMD_BYTES), (VTX_VA, VTX, VTX_BYTES)):
            for i in range(0, n, 4096):
                struct.pack_into('<I', table, (va + i - VA) // 1024, pa + i | (3 if va == RING_VA else 2))
        self.pte = struct.unpack('<%dI' % (len(table) // 4), table)
        # everything between the pages gets a pattern; a page of a surface is never next to another one
        self.used = sorted(self.pte[(va + i - VA) >> 12] & ~4095 for va, n in self.surface for i in range(0, n, 4096))
        self.lo, self.hi = self.used[0] - 4096, self.used[-1] + 8192
        m.do('memset 0x%x 0x%x 0xa5' % (self.lo, self.hi - self.lo))
        self.now = [self.file('before%03d' % i) for i in range(len(self.surface))]
        for i, b in enumerate(self.now):
            self.put(i, b)
        m.write(PT, bytes(table))
        # the order of the public drivers; the values are those of hd2gl_pm4.h
        for r, v in ((0x46, 0), (0x47, 0xfffff000), (0x40, 0x01555551), (0x41, VA | 0x400), (0x42, PT), (0x45, 3), (0xa42, 7),
                     (0xf02, 0), (0x1c0, RING_VA), (0x1c1, 1 << 27 | 12), (0x1f6, 0)):
            m.reg(r, v)
        self.at, self.fence = 0, 0
        self.run(self.file('init'), b'')

    def file(self, name):
        return open(os.path.join(self.dir, name + '.bin'), 'rb').read()

    def pages(self, i):
        va, n = self.surface[i]
        for k in range(0, n, 4096):
            yield k, self.pte[(va + k - VA) >> 12] & ~4095, min(4096, n - k)

    def put(self, i, data):
        for k, pa, n in self.pages(i):
            self.m.write(pa, data[k:k + n])

    def get(self, i):
        return b''.join(self.m.read(pa, n) for k, pa, n in self.pages(i))

    def run(self, cmd, vtx):
        assert len(cmd) <= CMD_BYTES and len(vtx) <= VTX_BYTES
        self.m.write(CMD, cmd)
        self.m.write(VTX, vtx)
        self.fence += 1
        ring = struct.pack('<7I', 0xc0013f00, CMD_VA, len(cmd) // 4, 0xc0024600, 4, FENCE_VA, self.fence)
        if self.at + len(ring) > 0x8000:
            rest = (0x8000 - self.at) // 4
            self.m.write(RING + self.at, struct.pack('<I', 0x80000000) * rest)       # empty packets up to the end
            self.at = 0
        self.m.write(RING + self.at, ring)
        self.at += len(ring)
        self.m.reg(0x1c5, self.at // 4 % 0x2000)
        self.at %= 0x8000
        problems = []
        if struct.unpack('<I', self.m.read(FENCE, 4))[0] != self.fence:
            problems.append('fence not written')
        if self.m.reg(0xa43):
            problems.append('memory fault, status %x at %08x' % (self.m.reg(0xa43), self.m.reg(0x43)))
            self.m.reg(0xa44, 0xffffffff)
        return problems

    def gaps(self):
        used, data, bad = set(self.used), self.m.read(self.lo, self.hi - self.lo), []
        for p in range(self.lo, self.hi, 4096):
            if p not in used and data[p - self.lo:p - self.lo + 4096] != b'\xa5' * 4096:
                bad.append(p)
        return bad


def compare(i, got, want, low, high):
    """(padding and offset bytes changed, pixels differing by 1.. 3.. steps, pixels that rounding of corners does not explain, by how much, the first of them)"""
    w, h, px, stride, offset = SHAPE[i]
    outside = got[:offset] != want[:offset]
    n1 = n3 = n17 = worst = 0
    first = None
    for y in range(h):
        a = offset + y * stride
        outside |= got[a + w * px:a + stride] != want[a + w * px:a + stride]
        g, t = got[a:a + w * px], want[a:a + w * px]
        if g == t:
            continue
        for x in range(w):
            p, q = g[x * px:x * px + px], t[x * px:x * px + px]
            if p != q:
                d = max(abs(b - c) for b, c in zip(p, q))
                n1 += 1
                n3 += d > 2
                k = a + x * px
                d = max(max(l - b, b - u) for b, l, u in zip(p, low[k:k + px], high[k:k + px]))
                if d > 2:
                    n17 += 1
                    worst = max(worst, d)
                    first = first or (x, y, p.hex(), q.hex())
    return outside, n1, n3, n17, worst, first


def moved(data, pixels):
    """the corners of the lists, as if the builder had a fault; as many pixels of a 320 pixels wide target"""
    if not pixels:
        return data
    b = bytearray(data)
    for at in range(9 * 48, len(b), 48):
        struct.pack_into('<f', b, at, struct.unpack_from('<f', b, at)[0] + pixels / 160)
    return bytes(b)


def png(path, i, data):
    w, h, px, stride, offset = SHAPE[i]
    rows = bytearray()
    for y in range(h):
        rows.append(0)
        r = data[offset + y * stride:][:w * 4]
        for x in range(w):
            p = r[4 * x:4 * x + 3]
            rows += p[::-1] if i not in (2, 9) else p
    chunk = lambda t, b: struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b))
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(bytes(rows))) + chunk(b'IEND', b''))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('dir')
    ap.add_argument('--backend', default='soft', choices=['soft', 'gl'])
    ap.add_argument('--only', type=int)
    ap.add_argument('--trace')
    ap.add_argument('--port', type=int, default=4567)
    ap.add_argument('--control', type=float, default=0, help='move all corners this many pixels to the right: the test must then fail')
    ap.add_argument('--beside', action='store_true', help='without EMU.lock: only when its holder has agreed')
    ap.add_argument('--limit', type=int, default=110, help='seconds, then QEMU is ended')
    a = ap.parse_args()
    if not a.beside:
        try:
            fd = os.open(LOCK, os.O_CREAT | os.O_EXCL | os.O_WRONLY)
        except FileExistsError:
            raise SystemExit('EMU.lock is held: %s' % open(LOCK).read().strip())
        os.write(fd, b'B emu_gpu.py (qtest, no iOS)\n')
        os.close(fd)
    m, far, bad, lists, more, pixels = None, 0, 0, 0, 0, 0
    try:
        m = Machine(a)
        t = Test(m, a.dir)
        for n in range(1000):
            if not os.path.exists(os.path.join(a.dir, 'cmd%03d.bin' % n)):
                continue
            want = [t.file(TARGET[i] + '%03d' % n) if i in TARGET else b for i, b in enumerate(t.now)]
            if a.only is None or a.only == n:
                lists += 1
                pixels += sum(SHAPE[i][0] * SHAPE[i][1] for i in TARGET)
                problems, notes = t.run(t.file('cmd%03d' % n), moved(t.file('vtx%03d' % n), a.control)), []
                for i, w in enumerate(want):
                    got = t.get(i)
                    if got == w:
                        continue
                    outside, n1, n3, n17, worst, first = compare(i, got, w, *([t.file(c + TARGET[i] + '%03d' % n) for c in 'lh'] if i in TARGET else (w, w)))
                    if outside:
                        problems.append('surface %d: bytes outside the picture changed' % i)
                    if i not in TARGET:
                        problems.append('surface %d is only read, yet changed' % i)
                    notes.append('s%d: %d px differ, %d by >2, %d not explained%s' % (i, n1, n3, n17, ' by up to %d, first %s' % (worst, first) if first else ''))
                    far += n17
                    more += n3
                    if n17 and i in TARGET:
                        png(os.path.join(a.dir, 'gpu%03d-%d.png' % (n, i)), i, got)
                        png(os.path.join(a.dir, 'cpu%03d-%d.png' % (n, i)), i, w)
                bad += len(problems)
                print('%03d %s' % (n, '; '.join(problems + notes) or 'the same'))
            for i, w in enumerate(want):                 # a difference must not travel into the next list
                t.put(i, w)
            t.now = want
        g = t.gaps()
        bad += len(g)
        print('memory between the pages: %s' % ('WRITTEN at ' + ' '.join('%08x' % p for p in g[:8]) if g else 'untouched'))
        print('%d lists, %d problems, %d of %d pixels differ by more than 2, %d not explained by rounding of corners' % (lists, bad, more, pixels, far))
    finally:
        if m:
            m.close()
        if not a.beside:
            os.unlink(LOCK)
    return bad != 0 or far != 0


if __name__ == '__main__':
    sys.exit(main())
