"""feed.py SYMBOLS SECONDS   emulator only: hands invented positions to the kernel's ios6leo_gps_node_feed(), as the receiver's worker does, once a second.
SYMBOLS = a file with lines "ADDRESS NAME" of exactly the running kernel (nm). Uses the emulator's own debug door (gdb stub, 127.0.0.1): the serial
command `gps x` is stopped at its first instruction and led into the feed function instead, which returns to the caller. Nothing in the kernel changes.
The place is the middle of the sea (10 N 150 W); no place of the owner. Slot GPS_SLOT (default 2)."""
import datetime
import os
import socket
import subprocess
import sys
import time

sys.dont_write_bytecode = True
K = os.path.dirname(os.path.abspath(__file__))
N = int(os.environ.get('GPS_SLOT', '2'))
DOOR, SERIAL = int(os.environ.get('GPS_DOOR', 4500 + N)), 5560 + N
sym = {}
for line in open(sys.argv[1]):
    p = line.split()
    sym[p[-1].lstrip('_')] = int(p[0], 16) & ~1
CMD, FEED = sym['ios6leo_gps_command'], sym['ios6leo_gps_node_feed']


class Gdb:
    def __init__(self):
        self.s = socket.create_connection(('127.0.0.1', DOOR), 10)
        self.b = b''

    def send(self, t):
        t = t.encode()
        self.s.sendall(b'$' + t + b'#%02x' % (sum(t) & 255))

    def get(self, wait):
        self.s.settimeout(wait)
        while True:
            i = self.b.find(b'$')
            j = self.b.find(b'#', i)
            if i >= 0 and j >= 0 and len(self.b) >= j + 3:
                r, self.b = self.b[i + 1:j].decode('latin1'), self.b[j + 3:]
                self.s.sendall(b'+')
                return r
            d = self.s.recv(4096)
            if not d:
                sys.exit('the emulator closed the door')
            self.b += d

    def ask(self, t, wait=20):
        self.send(t)
        return self.get(wait)


def line(body):
    n = 0
    for c in body.encode():
        n ^= c
    return '$%s*%02X\r\n' % (body, n)


subprocess.run([sys.executable, '-B', K + r'\emu.py', sys.argv[3] if len(sys.argv) > 3 else 'gps', 'hmp', 'gdbserver tcp:127.0.0.1:%d' % DOOR], check=True)
g = Gdb()
g.ask('?')
taken = 0
serial = socket.create_connection(('127.0.0.1', SERIAL), 5)
serial.settimeout(0.05)
for i in range(int(sys.argv[2])):
    t = datetime.datetime.utcnow().strftime('%H%M%S.0')
    day = datetime.datetime.utcnow().strftime('%d%m%y')
    text = line('GPRMC,%s,A,1000.%04d,N,15000.0000,W,0.0,0.0,%s,,,A' % (t, i * 20, day)) + line('GPGGA,%s,1000.%04d,N,15000.0000,W,1,07,1.1,12.0,M,0.0,M,,' % (t, i * 20))
    assert g.ask('Z0,%x,2' % CMD) == 'OK'
    g.send('c')
    time.sleep(0.2)
    serial.sendall(b'gps x\r\n')
    r = g.get(120)
    regs = bytes.fromhex(g.ask('g'))
    pc, sp = (int.from_bytes(regs[4 * k:4 * k + 4], 'little') for k in (15, 13))
    assert pc == CMD, hex(pc)
    at = (sp - 2048) & ~7
    assert g.ask('M%x,%x:%s' % (at, len(text), text.encode().hex())) == 'OK'
    for k, v in ((0, at), (1, len(text)), (15, FEED)):
        assert g.ask('P%x=%s' % (k, v.to_bytes(4, 'little').hex())) == 'OK'
    assert g.ask('z0,%x,2' % CMD) == 'OK'
    ret = int.from_bytes(regs[4 * 14:4 * 14 + 4], 'little') & ~1
    assert g.ask('Z0,%x,2' % ret) == 'OK'
    g.send('c')
    g.get(60)
    regs = bytes.fromhex(g.ask('g'))
    taken += regs[0] & 1
    assert g.ask('z0,%x,2' % ret) == 'OK'
    g.send('c')
    try:
        while serial.recv(65536):
            pass
    except OSError:
        pass
    time.sleep(0.8)
    g.s.sendall(b'\x03')
    g.get(30)
g.send('D')
print('handed over %s, taken by the open device %d' % (sys.argv[2], taken))
