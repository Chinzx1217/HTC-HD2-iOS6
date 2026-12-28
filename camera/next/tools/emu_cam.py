"""emu_cam.py card FROM.qcow2 [N...]  next\\out\\emu\\cam-1.qcow2, -2, -3, -0: that test card (only read) plus one test build of leo-camera.dylib each; 0 = the real one
emu_cam.py auto KERNEL [1 2 3 0]  the whole library test without a hand: per card one start, unlock, open Camera, pictures and log -> next\\out\\emu\\N-*.png, N.log
emu_cam.py run N KERNEL | serial "CMD" ... | shot F | tap X Y | drag ... | key K | status | quit      by hand
KERNEL must carry leo_camera=1 in its boot line. Slot HD2_GL_SLOT (default 5): only with the coordinator's word and an EMU<slot>.lock that says "camera".
Hidden, below normal priority, no sound, -snapshot: nothing is kept. The emulator has no camera; only screen, shutter, saving and closing are tested here."""
import ctypes
import os
import re
import subprocess
import sys
import time

sys.dont_write_bytecode = True
ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
NEXT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.path.dirname(os.path.dirname(NEXT))
OUT, RAW = NEXT + r'\out\emu', W + r'\qemu\sd\virtual-sd.img'
S = int(os.environ.setdefault('HD2_GL_SLOT', '5'))
os.environ.setdefault('HD2_ARCHIVE', os.path.dirname(W))
os.environ.setdefault('HD2_QEMU', 'X:/qemu/bin/qemu-system-arm-gpu.exe')
sys.path[:0] = [W + r'\cydia\tools', W + r'\bt-rootfs\tools', W + r'\wifi-panel\tools', W + r'\tools', W + r'\music', 'X:/qemu']
import bt_emu as e  # noqa: E402
LIB = '/usr/lib/leo-camera.dylib'
CAMERA = (412, 110)                     # icon on the first page, checked by eye in N-1-home.png
SHUTTER = (240, 752)


def build(n):
    return NEXT + (r'\out\test-%d' % n if n else r'\out') + r'\leo-camera.dylib'


def make_cards(source, which):
    import runpy
    import emu_persist as ep
    import fatfile
    import hfs_add
    import overlay_card as oc
    import rootfs_patch as rp
    os.makedirs(OUT, exist_ok=True)
    real = rp.open_target
    for n in which:
        card = oc.install(RAW)
        rp.open_target, rp.qemu_running = real, lambda: False
        fatfile.open = lambda path, mode='rb', card=card: oc.View(card, '+' in mode)       # every script sees the overlay in memory only
        q = ep.Qcow(source)
        for t, at in enumerate(q.l1):
            for i in range(8192 if at else 0):
                c = t * 8192 + i
                if c * 65536 < card.size and q.where(c):
                    q.seek(c * 65536)
                    d = q.read(65536)
                    for s in range(len(d) // 512):
                        card.d[c * 128 + s] = d[s * 512:s * 512 + 512]
        keep, sys.argv = sys.argv, ['card_lib.py', RAW, '--write', '--file', build(n)]
        try:
            runpy.run_path(NEXT + r'\tools\card_lib.py', run_name='__main__')
        except SystemExit as x:
            if x.code:
                sys.exit('card %d: %s' % (n, x.code))
        finally:
            sys.argv = keep
        with open(build(n), 'rb') as f:
            assert hfs_add.Changes(fatfile.FatFile(RAW, 'ios6/ROOTFS.HFS')).v.read_file(LIB) == f.read()
        e.qcow2(OUT + r'\cam-%d.qcow2' % n, RAW, card.d, card.size)


def mine():
    lock = W + r'\out\EMU%d.lock' % S
    if not os.path.exists(lock) or 'camera' not in open(lock).read():
        sys.exit('EMU%d.lock is not ours' % S)


def emulator(args, n=0):
    plain = subprocess.Popen

    class Idle(plain):
        def __init__(self, argv, *a, **k):
            if k.get('creationflags', 0) & 0x60:
                k['creationflags'] = k['creationflags'] & ~0x60 | 0x4000        # below normal, the word of 25 Dec
            super().__init__(argv, *a, **k)
    subprocess.Popen = Idle
    e.N, e.OUT, e.DISK = S, OUT, OUT + r'\cam-%d.qcow2' % n
    e.emulator(args)


def call(*a, limit=700):
    r = subprocess.run([sys.executable, '-B', os.path.abspath(__file__)] + [str(x) for x in a], capture_output=True, text=True, errors='replace', timeout=limit)
    return r.stdout + r.stderr


def con(cmd):
    return call('serial', cmd)


def camera_pid():
    m = re.search(r'^\s*(\d+)\s+\d+\s+Camera\s*$', con('ps'), re.M)
    return int(m.group(1)) if m else 0


def bright(png):
    from PIL import Image, ImageStat
    return ImageStat.Stat(Image.open(png).convert('L')).mean[0]


def lines():
    text = ''
    for f in ('usb-serial.log', 'uart1.log', 'uart2.log'):
        p = W + r'\qemu\run-%d' % S + '\\' + f
        if os.path.exists(p):
            text += open(p, encoding='latin-1').read()
    return text


def auto(kernel, which):
    mine()
    if 'not running' not in call('status'):
        sys.exit('an emulator is already running in this slot')
    sys.path.insert(0, W + r'\tools')
    import kargs
    with open(kernel, 'rb') as f:
        z = f.read()
    at, size = kargs.find(z)
    if b'leo_camera=1' not in z[at:at + size].split(b'\0')[0].split():
        sys.exit('this kernel has no leo_camera=1 in its line')
    for n in which:
        def shot(name):
            call('shot', OUT + r'\%d-%s.png' % (n, name))
        print('=== build', n, time.strftime('%H:%M:%S'), flush=True)
        print(call('run', n, kernel).strip()[-300:])
        print(call('wait-lit', 600).strip()[-200:])
        time.sleep(20)
        for i in range(4):                              # slow pull; the screen may have gone dark meanwhile
            call('key', 'home:400')
            time.sleep(8)
            call('drag', 78, 720, 460, 720, 2500)
            time.sleep(9)
            shot('0-lock')
            light = bright(OUT + r'\%d-0-lock.png' % n)
            print('brightness', light)                  # lock screen 73, home screen 113, dark 0
            if light > 95:
                break
        shot('1-home')
        call('tap', *CAMERA)
        born, pid = time.time(), 0
        while not pid and time.time() - born < 40:
            pid = camera_pid()
        print('Camera pid', pid)
        time.sleep(3)
        shot('2-open')
        if n == 1:
            time.sleep(15)
            shot('3-later')
            call('tap', *SHUTTER)
            time.sleep(2)
            shot('4-shutter')
            time.sleep(15)
            shot('5-after')
            print('still open:', camera_pid() == pid != 0)
            call('tap', 40, 752)                        # the small picture in the corner
            time.sleep(12)
            shot('6-corner')
            call('key', 'home')
            time.sleep(6)
            shot('7-home')
            time.sleep(4)
        else:                                           # must close by itself: 5 s of waiting, 3 s of message; the emulator is slower
            while camera_pid() and time.time() - born < 120:
                time.sleep(1)
            print('closed by itself after %.0f s' % (time.time() - born) if not camera_pid() else 'STILL OPEN after 120 s')
            shot('3-end')
        with open(OUT + r'\%d.log' % n, 'w', encoding='utf-8') as f:
            f.write(lines())
        for x in lines().splitlines():
            if re.search(r'leo-camera|HD2Camera|comm=Camera|panic|LEOCRASH|tccd.*(deny|denied)|assetsd.*(exit|signal)|leo-back: ', x):
                print('  ', x[:220])
        print(call('quit').strip()[-200:])
        time.sleep(4)


a = sys.argv[1:]
if not a:
    sys.exit(__doc__)
if a[0] == 'card' and len(a) > 1:
    make_cards(a[1], [int(x) for x in a[2:]] or [1, 2, 3, 0])
elif a[0] == 'auto' and len(a) > 1:
    auto(a[1], [int(x) for x in a[2:]] or [1, 2, 3, 0])
elif a[0] == 'run' and len(a) == 3:
    mine()
    emulator(['run', a[2]], int(a[1]))
elif a[0] == 'serial':
    sys.exit(subprocess.call([sys.executable, W + r'\qemu\serial-cmd.py', '--port', str(5560 + S)] + a[1:]))
elif a[0] in ('shot', 'tap', 'drag', 'key', 'status', 'quit', 'wait-lit', 'hmp'):
    if a[0] not in ('status', 'shot', 'wait-lit'):
        mine()
    emulator(a)
else:
    sys.exit(__doc__)
