"""images.py SERIALPORT PID|NAME : dyld images of a process outside the shared cache (through the monitor's peek)."""
import re
import socket
import struct
import sys
import time

s = socket.create_connection(('127.0.0.1', int(sys.argv[1])), 5)
s.settimeout(0.1)


def cmd(c, until, t=6):
    s.sendall(c.encode() + b'\r')
    out, end = '', time.time() + t
    while time.time() < end:
        try:
            out += s.recv(65536).decode('latin1').replace('\r', '')
        except socket.timeout:
            pass
        m = re.search(until, out, re.S)
        if m:
            return m
    return None


def peek(a, n):
    out = b''
    while n > 0:
        k = min(n, 32)
        m = cmd('peek %s %x %d' % (pid, a, k), r'peek \d+ %x %d\n((?:[0-9a-f?]{8}[ \n]+)+|\(0 of)' % (a, k))
        if not m or m[1][0] == '(':
            return out
        w = re.findall(r'[0-9a-f]{8}', m[1])
        out += b''.join(struct.pack('<I', int(x, 16)) for x in w[:k])
        a, n = a + 4 * k, n - k
    return out


pid = sys.argv[2]
time.sleep(0.3)
if not pid.isdigit():
    pid = cmd('ps', r'(\d+)\s+1 %s' % pid)[1]
info = int(cmd('stack ' + pid, r'pid=%s .*?image-infos=(\w+)' % pid)[1], 16)
ver, count, arr = struct.unpack('<III', peek(info, 3))
print('pid', pid, 'version', ver, 'images', count)
rows = peek(arr, count * 3)
for i in range(len(rows) // 12):
    load, path, _m = struct.unpack_from('<III', rows, 12 * i)
    if 0x2ff00000 < load < 0x40000000:
        continue
    d = peek(path & ~3, 32)[path & 3:]
    print('%3d %08x %s' % (i, load, d[:d.find(b'\0')].decode('latin1')))
