"""prof.py NAME BASE:SLIDE "serial command" GUESTMS [HOSTSECONDS]   gives the command (touch swipe ...) on emulator 2, then samples the processor:
every sample stops the machine, reads guest time (GPT, 32768 Hz), registers and the chain of return addresses, and lets it go on.
Kept in out\\NAME.pkl; report.py reads it."""
import os
import pickle
import re
import socket
import struct
import sys
import time

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, 'X:/qemu')
import hd2  # noqa: E402

name, spot, command, guest = sys.argv[1:5]
limit = float(sys.argv[5]) if len(sys.argv) > 5 else 55
q = hd2.Qmp(4452)
s = socket.create_connection(('127.0.0.1', 5562), timeout=5)
s.settimeout(0)
tmp = HERE.replace('\\', '/') + '/out/m.bin'


def ticks():
    return int(re.search(r'ac100000: \S+ 0x(\w+)', q.hmp('xp /2wx 0xac100000'))[1], 16)


def words(a, n):
    r = q.hmp('x /%dwx 0x%x' % (n, a))
    v = [int(x, 16) for x in re.findall(r'0x(\w{8})\b', re.sub(r'(?m)^\w+:', '', r))]
    return v if len(v) == n else None


rows, first = [], ticks()
s.setblocking(True)
s.sendall(command.encode() + b'\r')
s.settimeout(0)
end, serial = time.time() + limit, b''
while time.time() < end:
    try:
        serial += s.recv(65536)
    except (BlockingIOError, socket.timeout):
        pass
    q.cmd('stop')
    try:
        t = ticks()
        r = q.hmp('info registers')
        reg = {int(a): int(b, 16) for a, b in re.findall(r'R(\d\d)=(\w{8})', r)}
        mode = re.search(r'PSR=\w+ \S+ \S \S*?(\w{3}\d\d)', r)
        chain, fp = [reg[15], reg[14]], reg[7]
        if reg[15] < 0x80000000:
            for _ in range(60):
                if fp & 3 or not 0x1000 < fp < 0x80000000:
                    break
                w = words(fp, 2)
                if not w:
                    break
                chain.append(w[1])
                if w[0] <= fp:
                    break
                fp = w[0]
        rows.append((t, mode[1] if mode else '', reg[13], chain, reg[0]))
    finally:
        q.cmd('cont')
        time.sleep(0.008)
    if (t - first) / 32.768 > float(guest):
        break
with open(HERE + r'\out\%s.pkl' % name, 'wb') as f:
    pickle.dump((spot, command, first, rows, serial), f)
print('%d samples, %.0f ms of guest time in %.0f s' % (len(rows), (rows[-1][0] - first) / 32.768, limit - (end - time.time())))
print(serial.decode('latin1')[-300:])
