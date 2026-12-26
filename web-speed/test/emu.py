"""emu.py card BASE.qcow2 [DYLIB]   web-speed\\out\\ws-sd.qcow2: a copy of that emulator card, with DYLIB as /usr/lib/leo-tls.dylib when given
emu.py run KERNEL [ARGS] | net | start | go HOST | log [WORD] | serial "CMD" ... | any hd2.py command (shot tap drag key hmp wait-lit status quit)
Slot 5 only (QMP 4455, serial 5565, network 7305). out\\EMU5.lock must hold "web-speed". Hidden, idle, no sound; -snapshot: the card file is not changed."""
import os
import re
import subprocess
import sys
import time

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.dont_write_bytecode = True
os.environ.setdefault('HD2_QEMU', 'X:/qemu/bin/qemu-system-arm-gpu.exe')
sys.path[:0] = [W + r'\bt-rootfs\tools', W + r'\wifi-panel\tools', W + r'\tools', W + r'\cydia\tools', W + r'\music']
import bt_emu as e  # noqa: E402
import rootfs_patch  # noqa: E402

N, OUT, LINK = 5, W + r'\web-speed\out', 7305
e.N, e.OUT, e.DISK = N, OUT, OUT + r'\ws-sd.qcow2'
REAL = rootfs_patch.open_target
plain = subprocess.Popen


class Idle(plain):
    def __init__(self, argv, *a, **k):
        if k.get('creationflags', 0) & 0x60:
            k['creationflags'] = k['creationflags'] & ~0x60 | (0x4000 if os.path.exists(W + r'\out\BUILD.lock') else 0x20)
        if isinstance(argv, list) and '-nic' in argv:
            nic = 'user,model=bcm4329,restrict=on'
            assert argv.count(nic) == 1, 'the network option looks different'
            argv = ['socket,model=bcm4329,connect=127.0.0.1:%d' % LINK if x == nic else x for x in argv]
        super().__init__(argv, *a, **k)


def call(*a):
    return subprocess.run([sys.executable, '-B', __file__] + list(a), capture_output=True, text=True).stdout


def card(base, lib):
    import emu_persist as ep
    import fatfile
    import overlay_card as oc
    raw = W + r'\qemu\sd\virtual-sd.img'
    old = ep.Qcow(base)
    c = oc.install(raw)
    for n in range(old.size >> 16):
        if old.where(n):
            old.seek(n << 16)
            data = old.read(65536)
            c.d.update({(n << 7) + i: data[i * 512:i * 512 + 512] for i in range(128)})
    fatfile.open = lambda path, mode='rb': oc.View(c, '+' in mode)
    sys.modules['rootfs_patch'].open_target = REAL
    import card_tls_any
    if lib:                                             # by the real card script, through the permanent storage (all of it in memory only)
        sys.path[:0] = [W + r'\github\storage2', W + r'\cydia\tools']
        rootfs_patch.qemu_running = lambda: False
        import through
        for words in ([], ['--write'], []):
            assert not through.run(W + r'\web-speed\tools\card_tls.py', raw, words)
    else:
        card_tls_any.show(raw)
    e.qcow2(e.DISK, raw, c.d, c.size)


def main():
    a = sys.argv[1:]
    if not a:
        sys.exit(__doc__)
    if a[0] == 'card':
        sys.path[:0] = [os.path.dirname(os.path.abspath(__file__)), W + r'\hd2-settings\next\tools']
        return card(os.path.abspath(a[1]), a[2] if len(a) > 2 else None)
    subprocess.Popen = Idle
    if a[0] == 'run':
        lock = W + r'\out\EMU5.lock'
        if not os.path.exists(lock) or 'web-speed' not in open(lock).read():
            sys.exit('EMU5.lock is not ours')
        e.emulator(a)
    elif a[0] == 'net':
        p = plain([sys.executable, '-B', W + r'\web-speed\test\net2.py', str(LINK), OUT + r'\net.log'], creationflags=0x4000 | 0x08000000 | 0x200)
        print('net2.py is process', p.pid)
    elif a[0] == 'serial':
        sys.exit(subprocess.call([sys.executable, W + r'\qemu\serial-cmd.py', '--port', '5565'] + a[1:]))
    elif a[0] == 'log':
        want = re.compile(a[1] if len(a) > 1 else r'LEOCRASH|panic|leo-tls|MobileSafari|jetsam|killed|dyld', re.I)
        for line in open(W + r'\qemu\run-5\usb-serial.log', encoding='latin-1').read().splitlines():
            if want.search(line):
                print(line[:300])
    elif a[0] == 'start':
        print(call('wait-lit', '500'))
        time.sleep(5)
        print(call('drag', '60', '715', '430', '715', '900'))
        time.sleep(8)
        print(call('shot', OUT + r'\home.png'))
    elif a[0] == 'go':                                  # Safari's address field: clear, type, Go (as web\\test\\s.py)
        rows = (('qwertyuiop', 24, 48, 492), ('asdfghjkl', 48, 48, 582), ('zxcvbnm', 96, 48, 672), ('./', 160, 80, 762))
        for x, y, w in ((150, 95, 8), (348, 95, 4)):
            call('tap', str(x), str(y), '200')
            time.sleep(w)
        for ch in a[1]:
            for row, x, step, y in rows:
                if ch in row:
                    call('tap', str(x + step * row.index(ch)), str(y), '400')
                    time.sleep(2)
        call('shot', OUT + r'\typed.png')
        if 'nogo' not in a:
            call('tap', '420', '762', '200')
    else:
        e.emulator(a)


if __name__ == '__main__':
    main()
