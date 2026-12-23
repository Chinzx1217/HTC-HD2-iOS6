#!/usr/bin/env python3
"""Trace kernel function calls and their return values through QEMU's gdb stub.
usage: kbreak.py mach_kernel.sys [--port 1234] [--max N] _sym [_sym...]
Start the stub first:  hd2.py hmp "gdbserver tcp:127.0.0.1:1234"
Prints r0-r3 at entry and r0 at return for every call, then keeps going."""
import socket, struct, sys
sys.path.insert(0, __import__('os').path.dirname(__file__))
from sb_relink import kernel_symbols

class Rsp:
    def __init__(self, port):
        self.s = socket.create_connection(('127.0.0.1', port)); self.buf = b''
    def send(self, data):
        pkt = b'$' + data.encode() + b'#' + b'%02x' % (sum(data.encode()) & 255)
        self.s.sendall(pkt)
    def recv(self):
        while True:
            while b'#' not in self.buf or len(self.buf) < self.buf.index(b'#') + 3:
                d = self.s.recv(65536)
                if not d: raise EOFError
                self.buf += d
            st = self.buf.find(b'$'); en = self.buf.index(b'#', st)
            body = self.buf[st + 1:en]; self.buf = self.buf[en + 3:]
            self.s.sendall(b'+')
            return body.decode('latin-1')
    def cmd(self, data):
        self.send(data); return self.recv()
    def regs(self):
        raw = bytes.fromhex(self.cmd('g')[:16 * 8])
        return struct.unpack('<16I', raw)
    def bp(self, addr, on=True):
        return self.cmd('%s0,%x,%d' % ('Z' if on else 'z', addr & ~1, 2 if addr & 1 else 4))

def main():
    a = sys.argv[1:]; port = 1234; limit = 40
    if '--port' in a: i = a.index('--port'); port = int(a[i + 1]); del a[i:i + 2]
    if '--max' in a: i = a.index('--max'); limit = int(a[i + 1]); del a[i:i + 2]
    syms = kernel_symbols(a[0])
    watch = {syms[n] & ~1: n for n in a[1:]}
    g = Rsp(port)
    g.cmd('?')
    for n in a[1:]:
        print('break', n, '%08x' % syms[n], g.bp(syms[n]), flush=True)
    pending = {}
    for _ in range(limit * 2):
        g.cmd('c')
        r = g.regs(); pc = r[15]
        if pc in watch and pc not in pending.values():
            ret = r[14]
            print('%s(r0=%08x r1=%08x r2=%08x r3=%08x) lr=%08x' % (watch[pc], r[0], r[1], r[2], r[3], ret), flush=True)
            g.bp(pc | 1, False); g.bp(ret); pending[ret & ~1] = pc
        elif pc in pending:
            print('   -> returned %d (0x%08x)' % (struct.unpack('<i', struct.pack('<I', r[0]))[0], r[0]), flush=True)
            g.bp(pc | 1, False); g.bp(pc, False); g.bp(pending[pc] | 1); del pending[pc]
        else:
            print('stop at %08x' % pc, flush=True)
    g.s.close()

main()
