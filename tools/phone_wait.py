"""Wait until the HD2 shows up on this PC, then print how and exit.

  phone_wait.py [SECONDS]

"serial COMx"  iOS is running with the USB monitor (VID 1209 PID 4D32)
"card X:"      MAGLDR USB Mass Storage: a drive that has ios6\\ROOTFS.HFS
Reads only. A serial port is captured at once (log on) into
work/out/phone-<time>.log until it has been gone for 30 s, so nothing from the
first seconds is lost.
"""
import os
import sys
import time

import serial
from serial.tools import list_ports

OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'out')


def port():
    for p in list_ports.comports():
        if (p.vid, p.pid) == (0x1209, 0x4D32):
            return p.device
    return None


def card():
    for c in 'GHIJKLMNOPRSTUVW':
        try:
            if os.path.isfile(c + ':\\ios6\\ROOTFS.HFS'):
                return c + ':'
        except OSError:
            pass
    return None


end = time.time() + (float(sys.argv[1]) if len(sys.argv) > 1 else 6 * 3600)
while time.time() < end:
    c = card()
    if c:
        print('card', c)
        break
    p = port()
    if p:
        name = os.path.join(OUT, time.strftime('phone-%m%d-%H%M%S.log'))
        print('serial', p, name, flush=True)
        last = t0 = time.time()
        with open(name, 'wb') as f:
            s = None
            # 90 s of capture, then hand the port over to the interactive tools
            while time.time() - t0 < 90 and time.time() - last < 30:
                try:
                    if s is None:
                        s = serial.Serial(port() or p, 115200, timeout=0.3)
                        s.dtr = True
                        s.write(b'log on\r')
                    d = s.read(8192)
                    last = time.time()
                    if d:
                        f.write(d)
                        f.flush()
                except (OSError, serial.SerialException):
                    if s:
                        s.close()
                    s = None
                    time.sleep(0.5)
            if s:
                s.close()
        print('captured', os.path.getsize(name), 'bytes in', int(time.time() - t0), 's')
        break
    time.sleep(1)
else:
    print('nothing appeared')
