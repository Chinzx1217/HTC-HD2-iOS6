"""d.py STEP ...   drives emulator 2 in guest time (GPT clock). X,Y are panel pixels (480x800).
tap:X:Y[:MS]  hold:X:Y  move:X:Y:MS (finger stays down)  up  drag:X:Y:X2:Y2:MS  key:NAME[:MS]  w:MS  shot:NAME  vib (keyvib counters)  ser:TEXT"""
import re
import socket
import sys
import time

sys.dont_write_bytecode = True
sys.path[:0] = ['X:/qemu']
import hd2  # noqa: E402

S = r'D:/scratch\folderkeys'
q = hd2.Qmp(4452)
pos = [0, 0]


def tick():
    return int(re.search(r'ac100000: \S+ 0x(\w+)', q.hmp('xp /2wx 0xac100000'))[1], 16)


def wait(ms):
    t = tick()
    while (tick() - t & 0xffffffff) / 32.768 < ms:
        time.sleep(0.05)


def glide(x, y, ms):
    x0, y0 = pos
    n = max(4, int(ms / 30))
    for i in range(1, n + 1):
        q._move(x0 + (x - x0) * i / n, y0 + (y - y0) * i / n)
        wait(ms / n)
    pos[:] = x, y


def down(x, y):
    q._move(x, y)
    q.event('btn', button='left', down=True)
    pos[:] = x, y


def up():
    q.event('btn', button='left', down=False)


def serial(text):
    s = socket.create_connection(('127.0.0.1', 5562), timeout=5)
    s.settimeout(0.3)
    out, end = b'', time.time() + 60
    s.sendall(text.encode() + b'\r')
    while time.time() < end and not re.search(rb'level=\d.*skipped=\d+' if text.startswith('keyvib') else rb'hd2> ', out):
        try:
            out += s.recv(65536)
        except socket.timeout:
            pass
    s.close()
    return out.decode('latin1')


for a in sys.argv[1:]:
    p = a.split(':')
    n = [int(x) for x in p[1:] if x.isdigit()]
    if p[0] == 'tap':
        down(*n[:2])
        wait(n[2] if n[2:] else 90)
        up()
        wait(150)
    elif p[0] == 'hold':
        down(*n[:2])
    elif p[0] == 'move':
        glide(*n)
    elif p[0] == 'up':
        up()
    elif p[0] == 'drag':
        down(*n[:2])
        wait(60)
        glide(*n[2:])
        up()
    elif p[0] == 'key':
        ev = {'type': 'qcode', 'data': p[1]}
        q.event('key', down=True, key=ev)
        wait(n[0] if n else 120)
        q.event('key', down=False, key=ev)
        wait(100)
    elif p[0] == 'w':
        wait(n[0])
    elif p[0] == 'shot':
        print(p[1], round(q.shot(S + '\\' + p[1] + '.png'), 1))
    elif p[0] == 'vib':
        print(re.search(r'level=\d.*', serial('keyvib'))[0])
    elif p[0] == 'ser':
        print(serial(a[4:]))
    else:
        sys.exit(a)
