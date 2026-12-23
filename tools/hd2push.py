#!/usr/bin/env python3
"""Send a file from the PC into an existing file on the HD2's SD card over the
USB debug serial ("put" command of the kernel monitor).

  hd2push.py --com COM32 out\\zImage XNUNEW/zImage
  hd2push.py --tcp 5555  out\\zImage XNUNEW/zImage      (emulator)
  hd2push.py --com COM32 HD2WIFI.CFG HD2WIFI.CFG --pad 10

The file on the card must already exist and be at least as large: only its
own sectors are overwritten, the directory and FAT are never touched.
"""
import argparse
import re
import socket
import sys
import time
import zlib


class Tcp:
    def __init__(self, port):
        self.s = socket.create_connection(('127.0.0.1', port), timeout=5)
        self.s.settimeout(0.05)

    def read(self):
        try:
            return self.s.recv(65536)
        except socket.timeout:
            return b''

    def write(self, data):
        self.s.settimeout(120)
        self.s.sendall(data)
        self.s.settimeout(0.05)


class Com:
    def __init__(self, name):
        import serial
        self.s = serial.Serial(name, 115200, timeout=0.05, write_timeout=120)
        self.s.dtr = True

    def read(self):
        return self.s.read(65536)

    def write(self, data):
        self.s.write(data)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--com')
    ap.add_argument('--tcp', type=int)
    ap.add_argument('--pad', type=int, default=0, help='pad byte (default 0)')
    ap.add_argument('--limit', type=int, default=0, help='send only the first N sectors (test)')
    ap.add_argument('--chunk', type=int, default=4096)
    ap.add_argument('file')
    ap.add_argument('dest')
    a = ap.parse_args()
    data = open(a.file, 'rb').read()
    data += bytes([a.pad]) * (-len(data) % 512)
    if a.limit:
        data = data[:a.limit * 512]
    sectors = len(data) // 512
    t = Com(a.com) if a.com else Tcp(a.tcp or 5555)

    def wait(pattern, seconds):
        end, got = time.time() + seconds, b''
        while time.time() < end:
            got += t.read()
            m = re.search(pattern, got)
            if m:
                return m, got
        return None, got

    wait(rb'\0', 0.5)                       # drop whatever was pending
    t.write(b'\r')
    wait(rb'hd2> ', 3)
    t.write(('put %s %d\r' % (a.dest, sectors)).encode())
    m, got = wait(rb'put ready sectors=(\d+) of (\d+)|put: [^\n]*|usage: [^\n]*', 60)
    if not m or not m.group(0).startswith(b'put ready'):
        sys.exit('phone refused: %s' % (m.group(0).decode() if m else repr(got[-200:])))
    print('slot %s sectors, sending %d sectors (%d bytes)' % (m.group(2).decode(), sectors, len(data)))
    start, tail, done = time.time(), b'', None
    final = rb'put (done|error|timeout) code=(-?\d+) sectors=(\d+) crc=([0-9a-f]{8})'
    for off in range(0, len(data), a.chunk):
        t.write(data[off:off + a.chunk])
        tail = (tail + t.read())[-400:]
        done = re.search(final, tail)
        if done:
            break
        if off % (a.chunk * 64) == 0:
            sys.stdout.write('\r%5.1f%%  %d s' % (100.0 * off / len(data), time.time() - start))
            sys.stdout.flush()
    if not done:
        done, got = wait(final, 120)
        if not done:
            done = re.search(final, tail + got)
    print()
    if not done:
        sys.exit('no final answer from the phone')
    crc = '%08x' % (zlib.crc32(data) & 0xffffffff)
    print('phone: %s  host crc=%s  %.0f s' % (done.group(0).decode(), crc, time.time() - start))
    if done.group(1) != b'done' or int(done.group(3)) != sectors or done.group(4).decode() != crc:
        sys.exit('PUSH FAILED')
    print('PUSH OK')


if __name__ == '__main__':
    main()
