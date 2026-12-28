"""turn.py start KERNEL CARD [+ARG ...]   card copy into c23, start the emulator (slot 3, Idle), wait for the lock screen, leave it running
turn.py do "shot NAME" "tap X Y [MS]" "drag X Y X2 Y2 MS" "key K MS" "wait S" "settle NAME" "serial CMD" ...   one after the other
turn.py log [PATTERN]                    the lines of the serial log that match
turn.py msgbufp                          address of _msgbufp in the kernel that was built last (for shut_emu.py)
Power off afterwards: HD2_SHUT_ATTACH=1 shut_emu.py KERNEL NAME."""
import ctypes
import os
import re
import shutil
import struct
import subprocess
import sys
import time

sys.dont_write_bytecode = True
os.environ['HD2_GL_SLOT'] = '3'
W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SCR = r'D:/scratch\emu23'
E = W + r'\cydia\out\emu' + '\\'
CARD = 'c23\\shut-3-sd.qcow2'
os.environ['HD2_PERSIST_CARD'] = CARD
ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
OUT = W + r'\shutdown\out'
LOG = r'X:\qemu\run-3\usb-serial.log'


def msgbufp():
    with open(W + r'\xnu-hd2\xnu\BUILD\obj\RELEASE_ARM_QSD8250_LEO\mach_kernel.sys', 'rb') as f:
        d = f.read()
    at = 28
    for _ in range(struct.unpack_from('<I', d, 16)[0]):
        cmd, size = struct.unpack_from('<2I', d, at)
        if cmd == 2:
            sym, n, strs, _len = struct.unpack_from('<4I', d, at + 8)
            for i in range(n):
                s, _t, _s, _d, value = struct.unpack_from('<IBBHI', d, sym + 12 * i)
                if d[strs + s:strs + s + 9] == b'_msgbufp\0' and value:
                    return value
        at += size
    sys.exit('no _msgbufp')


def tools():
    sys.path[:0] = [W + r'\cydia\tools', W + r'\gpu-gl\test', W + r'\tools', r'X:\qemu']
    import gl_emu as g
    import hd2
    g.OUT = g.PICS = OUT
    return g, hd2.Qmp(4453, timeout=600)


def start(kernel, card, more):
    sys.path[:0] = [W + r'\tools']
    import kargs
    base = (SCR + r'\virtual-sd.img').replace('\\', '/').encode()
    shutil.copyfile(E + card, E + CARD)
    with open(E + CARD, 'r+b') as f:
        h = f.read(65536)
        at, size = int.from_bytes(h[8:16], 'big'), int.from_bytes(h[16:20], 'big')
        assert not any(h[at + size:at + len(base)]) and at + len(base) < 65536
        f.seek(at)
        f.write(base)
        f.seek(16)
        f.write(len(base).to_bytes(4, 'big'))
    z = open(kernel, 'rb').read()
    at, slot = kargs.find(z)
    line = z[at:at + slot].split(b'\0')[0].decode().split()
    for r in more:
        line = [x for x in line if x.split('=')[0] != r[1:].split('=')[0]] + [r[1:]]
    r = subprocess.run([sys.executable, '-B', W + r'\cydia\tools\emu_persist.py', 'run', os.path.abspath(kernel), ' '.join(line)],
                       capture_output=True, text=True, creationflags=0x08000000)
    print((r.stdout + r.stderr).strip()[-300:], flush=True)
    if r.returncode:
        sys.exit(1)
    for _ in range(60):
        try:
            g, q = tools()
            break
        except OSError:
            time.sleep(1)
    pid = int(open(r'X:\qemu\run-3\qemu.pid').read().split()[0])
    k = ctypes.windll.kernel32
    k.OpenProcess.restype = ctypes.c_void_p
    k.SetPriorityClass(ctypes.c_void_p(k.OpenProcess(0x0200, False, pid)), 0x40)
    t = g.Test.__new__(g.Test)
    t.q, t.ref, t.lines, t.good = q, {}, [], True
    began = time.time()
    i = t.at_lock('b24-lock', 3000)
    print('lock screen %s after %d s of the PC, emulator %d' % ('THERE' if i else 'NOT there', time.time() - began, pid))
    log('panic|leo-search|Leo seal|SpringBoard ended|leo-cell|LEOCRASH')


def log(pattern='panic|leo-search|SpringBoard ended|LEOCRASH|LEOSHUT|LEONIGHT'):
    with open(LOG, 'rb') as f:
        for x in f.read().decode('latin1').replace('\r', '').split('\n'):
            if re.search(pattern, x):
                print(x[:240])


def do(steps):
    g, q = tools()
    for s in steps:
        w, *a = s.split()
        if w == 'shot':
            print(a[0], 'brightness %.0f' % g.bright(g.look(q, a[0])))
        elif w == 'settle':
            print(a[0], 'brightness %.0f' % g.bright(g.settle(q, a[0], seconds=120)))
        elif w == 'tap':
            q.tap(int(a[0]), int(a[1]), int(a[2]) if a[2:] else 350)
        elif w == 'drag':
            q.tap(int(a[0]), int(a[1]), int(a[4]), drag_to=(int(a[2]), int(a[3])))
        elif w == 'key':
            q.key(a[0], int(a[1]))
        elif w == 'wait':
            time.sleep(float(a[0]))
        elif w == 'serial':
            c = g.Serial()
            c.s.sendall(' '.join(a).encode() + b'\r')
            time.sleep(15)
            print(c.since(0)[-2500:])
            c.s.close()
        else:
            sys.exit('unknown step ' + s)


if __name__ == '__main__':
    a = sys.argv[1:]
    if a[:1] == ['start'] and len(a) >= 3:
        start(a[1], a[2], a[3:])
    elif a[:1] == ['do']:
        do(a[1:])
    elif a[:1] == ['log']:
        log(*a[1:2])
    elif a == ['msgbufp']:
        print(hex(msgbufp()))
    else:
        sys.exit(__doc__)
