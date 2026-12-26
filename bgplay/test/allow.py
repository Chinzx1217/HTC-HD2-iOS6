"""allow.py SLIDE SECONDS X,Y     breakpoints in the shared cache (emulator slot 5), then a tap: what mediaserverd says to "may this app start playing".
Prints pid, application state (4 = background, 8 = front, 2 = suspended), flags, answer"""
import os
import re
import socket
import struct
import sys
import time

sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path[:0] = [W + r'\folderkeys\tools', 'X:/qemu']
import bp  # noqa: E402
import hd2  # noqa: E402

slide, limit, spot = int(sys.argv[1], 16), float(sys.argv[2]), sys.argv[3]
AT = {0x3168adc2: 'state', 0x3168ae18: 'begin (guts)', 0x3168bf18: 'temporary assertion', 0x30256580: 'AVAudioSession setActive',
      0x3168adf6: 'NO'}
for x in os.environ.get('MORE', '').split():
    a, n = x.split('=')
    AT[int(a, 16)] = n
q = hd2.Qmp(4455)
if 'gdb' not in q.hmp('info chardev').lower():
    print(q.hmp('gdbserver tcp:127.0.0.1:4465').strip())
if spot != '-':
    import threading
    threading.Timer(5, lambda: q.tap(*map(int, spot.split(',')), 350)).start()
q.cmd('stop')
g = bp.Gdb(4465)
g.ask('?')
for a in AT:
    assert g.ask('Z0,%x,2' % (a + slide)) == 'OK', hex(a)
end, first = time.time() + limit, time.time()
try:
    while time.time() < end:
        g.send('c')
        try:
            r = g.recv(max(1, end - time.time()))
        except socket.timeout:
            break
        R = g.regs()
        pc = (R[15] & ~1) - slide
        note = ''
        if pc in (0x3168adc2, 0x3168adf6):
            m = g.mem(R[4] + 0x80, 0x90)
            if m:
                w = lambda o: struct.unpack_from('<i', m, o - 0x80)[0]  # noqa: E731
                note = 'pid %d other-pid %d new-state r0=%d old-state %d 8f=%d ent=%d known=%d' % (w(0xb0), w(0xc0), R[0], w(0xf0), m[0xf], m[0x28], m[0x57])
        print('%6.1f %s %s r0=%x r1=%x r2=%x r4=%x r5=%x r6=%x lr=%x' % (time.time() - first, AT.get(pc, hex(pc)), note, R[0], R[1], R[2], R[4], R[5], R[6],R[14] - slide & 0xffffffff), flush=True)
        if pc in AT:
            a = pc + slide
            g.ask('z0,%x,2' % a)
            g.ask('s')
            g.ask('Z0,%x,2' % a)
finally:
    try:
        g.s.sendall(b'\x03')
        try:
            g.recv(5)
        except socket.timeout:
            pass
        for a in AT:
            g.ask('z0,%x,2' % (a + slide))
        g.send('D')
        g.recv(5)
    except (OSError, SystemExit):
        pass
    q.cmd('cont')
