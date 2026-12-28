r"""emu.py card [KEY=N ...] [weather] [LANG]   my card: switches\out\emu\en.qcow2 (only read) + home1228\out\leo-search.dylib + the choices
emu.py kernel                      out\zImage-B22-phone with the fourth library hash changed to mine (test only, no build)
emu.py run ["ARGS"]                emulator slot 6, hidden, BelowNormal, takes out\EMU6.lock; what the guest writes stays on my card
emu.py do STEP ...                 tap:X:Y[:MS] hold:X:Y move:X:Y:MS up drag:X:Y:X2:Y2:MS key:NAME[:MS] w:MS shot:NAME ser:TEXT   (guest time, panel pixels 480x800)
emu.py quit                        ends it properly and gives the lock back"""
import ctypes
import hashlib
import os
import plistlib
import re
import socket
import struct
import subprocess
import sys
import time

sys.dont_write_bytecode = True
H = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W, N = os.path.dirname(H), 6
T = r'D:/scratch\home'
RAW, PHONE, DISK, LOCK = W + r'\qemu\sd\virtual-sd.img', W + r'\switches\out\emu\en.qcow2', T + r'\home-sd.qcow2', W + r'\out\EMU6.lock'
WORD = 'home: slot 6, leo-search.dylib of 28 December\n'
os.makedirs(T, exist_ok=True)
os.environ.update(HD2_ARCHIVE=os.path.dirname(W), HD2_QEMU='X:/qemu/bin/qemu-system-arm-pair2.exe', HD2_GL_SLOT='6',
                  HTCLEO_BT_DEVICE='2', HTCLEO_BT_LOG=T.replace('\\', '/') + '/bt.log')
sys.path[:0] = [W + r'\cydia\tools', W + r'\gpu-gl\test', W + r'\bt-rootfs\tools', W + r'\wifi-panel\tools', W + r'\tools', W + r'\music',
                W + r'\cell\calls\ios', 'X:/qemu']
PREFS = '/private/var/mobile/Library/Preferences/'


def low():
    ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x4000)


def card(words):
    low()
    import bt_emu as e
    import emu_persist as ep
    import fatfile
    import overlay_card as oc
    import rootfs_patch as rp
    real = rp.open_target
    c = oc.install(RAW)
    rp.open_target = real
    rp.qemu_running = lambda: False                 # all of it is in memory
    fatfile.open = lambda path, mode='rb': oc.View(c, '+' in mode)
    q = ep.Qcow(PHONE)
    for k in range(-(-q.size // 65536)):
        if q.where(k):
            q.seek(k * 65536)
            d = q.read(65536)
            c.d.update((k * 128 + i, d[512 * i:512 * i + 512]) for i in range(128))
    q.close()
    import steps  # noqa: F401
    from grow import Grow, check
    g = Grow(fatfile.FatFile(RAW, 'ios6/ROOTFS.HFS'))

    def put(path, data, own=501, mode=0o600):
        print('  ', path, len(data), 'was', len(g.v.read_file(path)) if g.look(path) else None)
        g.put(path, data) if g.look(path) else g.file(path, data, own, own, mode)
    put('/usr/lib/leo-search.dylib', open(H + r'\out\leo-search.dylib', 'rb').read(), 0, 0o755)
    p = PREFS + 'org.htcleo.hd2settings.plist'
    have = plistlib.loads(g.v.read_file(p)) if g.look(p) else {}
    have.update({k: int(v) for k, v in (w.split('=') for w in words if '=' in w)})
    put(p, plistlib.dumps(have, fmt=plistlib.FMT_BINARY))
    if 'weather' in words:
        import datetime
        put(PREFS + 'com.apple.weather.plist', plistlib.dumps({'Celsius': True, 'ActiveCity': 0, 'PrefsVersion': '1.4', 'Cities': [
            {'Name': 'London', 'Woeid': '44418', 'Temperature': '26', 'BigIcon': 32, 'DataIsCelsius': True,
             'UpateTime': datetime.datetime.now(datetime.UTC).replace(tzinfo=None)}]}, fmt=plistlib.FMT_BINARY))
    for lang, loc in (('zh-Hans', 'zh_CN'), ('ja', 'ja_JP')):
        if lang in words:
            f = PREFS + '.GlobalPreferences.plist'
            v = plistlib.loads(g.v.read_file(f))
            v['AppleLanguages'] = [lang] + [x for x in v['AppleLanguages'] if x != lang]
            v['AppleLocale'] = loc
            put(f, plistlib.dumps(v, fmt=plistlib.FMT_BINARY))
    g.finish()
    check(g, g.plan())
    g.commit(fatfile.FatFile(RAW, 'ios6/ROOTFS.HFS', True))
    e.qcow2(DISK, RAW, c.d, c.size)


def ident(p):
    with open(p) as f:
        h = f.read()
    return [bytes(int(x, 16) for x in re.search(n + r'\[\d+\]=\{([^}]*)\}', h)[1].split(',')) for n in ('leo_search_sha256', 'leo_search_cdhash')] + [
        int(re.search(r'BYTES (\d+)', h)[1])]


def movw(rd, v):
    return struct.pack('<HH', 0xF240 | v >> 12 & 15 | (v >> 11 & 1) << 10, (v >> 8 & 7) << 12 | rd << 8 | v & 255)


def kernel():
    old, new = ident(W + r'\winkey\screen\out\leo_search_identity.h'), ident(H + r'\out\leo_search_identity.h')
    with open(W + r'\out\zImage-B22-phone', 'rb') as f:
        z = bytearray(f.read())
    assert z.count(old[0]) == 1
    i = z.find(old[0])
    z[i:i + 32] = new[0]

    def run_at(i, order):
        """twenty eor.w #byte with these bytes, not more than a few other instructions between them"""
        spots = []
        for k in order:
            for _ in range(8):
                if z[i + 1] == 0xf0 and z[i] & 0xf0 == 0x80 and z[i + 3] & 0xf0 == 0:
                    break
                i += 2
            else:
                return None
            if z[i + 2] != old[1][k]:
                return None
            spots.append((i + 2, k))
            i += 4
        return spots
    orders = [list(range(20)), [0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 9, 11, 12, 13, 14, 15, 16, 17, 18, 19]]
    found = [s for i in range(0, len(z) - 300, 2) if z[i + 1] == 0xf0 and z[i] & 0xf0 == 0x80 and z[i + 2] == old[1][0] for o in orders for s in [run_at(i, o)] if s]
    assert len(found) == 1, 'cdhash found %d times' % len(found)
    for at, k in found[0]:
        z[at] = new[1][k]
    first, n = found[0][0][0], 0
    for rd in range(15):
        for a in {movw(rd, old[2]), struct.pack('<HH', 0xF44F, 0x40B2 | rd << 8) if old[2] == 0x5900 else movw(rd, old[2])}:     # movw, or mov.w #0x5900
            i = z.find(a)
            while i >= 0:
                if not i % 2 and first - 0x4000 < i < first + 0x4000:
                    z[i:i + 4] = movw(rd, new[2])
                    n += 1
                i = z.find(a, i + 1)
    assert n == 1, 'size found %d times' % n
    with open(T + r'\zImage-home', 'wb') as f:
        f.write(z)
    print('zImage-home', hashlib.sha256(z).hexdigest()[:8])


def emulator(words):
    import bt_emu as e
    plain = subprocess.Popen

    class Kept(plain):
        def __init__(self, argv, *args, **k):
            if isinstance(argv, list):
                argv = [x for x in argv if x != '-snapshot']
            if k.get('creationflags', 0) & 0x60:
                k['creationflags'] = k['creationflags'] & ~0x60 | 0x4000
            super().__init__(argv, *args, **k)
    subprocess.Popen = Kept
    e.N, e.OUT, e.DISK = N, T, DISK
    e.emulator(words)


def count():
    r = subprocess.run(['tasklist', '/FO', 'CSV', '/NH'], capture_output=True, text=True, creationflags=0x08000000)
    return r.stdout.count('qemu-system-arm')


def do(words):
    import hd2
    q, pos = hd2.Qmp(4450 + N), [0, 0]

    def tick():
        return int(re.search(r'ac100000: \S+ 0x(\w+)', q.hmp('xp /2wx 0xac100000'))[1], 16)

    def wait(ms):
        t = tick()
        while (tick() - t & 0xffffffff) / 32.768 < ms:
            time.sleep(0.03)

    def glide(x, y, ms):
        x0, y0 = pos
        n = max(4, int(ms / 30))
        for i in range(1, n + 1):
            q._move(x0 + (x - x0) * i / n, y0 + (y - y0) * i / n)
            wait(ms / n)
        pos[:] = x, y

    def button(on):
        q.event('btn', button='left', down=on)

    def down(x, y):
        q._move(x, y)
        button(True)
        pos[:] = x, y
    for a in words:
        p = a.split(':')
        n = [int(x) for x in p[1:] if x.isdigit()]
        if p[0] == 'tap':
            down(*n[:2])
            wait(n[2] if n[2:] else 90)
            button(False)
            wait(150)
        elif p[0] == 'hold':
            down(*n[:2])
        elif p[0] == 'move':
            glide(*n)
        elif p[0] == 'up':
            button(False)
        elif p[0] == 'drag':
            down(*n[:2])
            wait(60)
            glide(*n[2:])
            button(False)
        elif p[0] == 'key':
            ev = {'type': 'qcode', 'data': p[1]}
            q.event('key', down=True, key=ev)
            wait(n[0] if n else 120)
            q.event('key', down=False, key=ev)
            wait(100)
        elif p[0] == 'w':
            wait(n[0])
        elif p[0] == 'shot':
            print(p[1], round(q.shot(T + '\\' + p[1] + '.png'), 1), flush=True)
        elif p[0] == 'ser':
            print(serial(a[4:]), flush=True)
        else:
            sys.exit(a)
    q.s.close()


def serial(text):
    r = subprocess.run([sys.executable, W + r'\qemu\serial-cmd.py', '--port', str(5560 + N), text], capture_output=True, text=True, errors='replace')
    return (r.stdout + r.stderr)[-3500:]


a = sys.argv[1:]
if a[:1] == ['card']:
    card(a[1:])
elif a == ['kernel']:
    kernel()
elif a[:1] == ['run']:
    if count() >= 3:
        sys.exit('three emulators run already: wait')
    if os.path.exists(LOCK):
        with open(LOCK) as f:
            assert f.read() == WORD, 'slot 6 belongs to somebody else'
    else:
        with open(LOCK, 'x') as f:
            f.write(WORD)
    emulator(['run', T + r'\zImage-home'] + a[1:])
elif a[:1] == ['do']:
    do(a[1:])
elif a == ['quit']:
    with open(LOCK) as f:
        assert f.read() == WORD, 'the lock is not mine'
    emulator(['quit'])
    os.remove(LOCK)
elif a == ['count']:
    print(count())
else:
    sys.exit(__doc__)
