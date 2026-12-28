"""emu.py card             web-sites\\out\\sites-sd.qcow2: an emulator card with 320 MB of storage, and card_web.py --no-bookmarks run on it through the storage
emu.py try              the same in memory only, every case after the other; no file is made
emu.py step [words]     card_web.py on that card (emulator off), e.g. after Safari has made its Bookmarks.db
emu.py run KERNEL [ARGS] | net | home | open HOST | type TEXT | log [WORD] | serial "CMD" ... | any hd2.py command (shot tap drag key wait-lit status quit)
Slot 9 only (QMP 4459, serial 5569, network 7309). Hidden, idle priority, no sound. What the phone writes stays in the card file."""
import ctypes
import os
import re
import subprocess
import sys
import time

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x4000)
sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
S = W + r'\web-sites'
os.environ.update(HD2_PERSIST_CARD='sites-sd.qcow2', HD2_GL_SLOT='9')
os.environ.setdefault('HD2_QEMU', 'X:/qemu/bin/qemu-system-arm-gpu.exe')
sys.path[:0] = [W + r'\cydia\tools', W + r'\bt-rootfs\tools', W + r'\storage2', W + r'\cell\calls\ios']
import emu_persist as ep  # noqa: E402

ep.OUT = S + r'\out'
ep.DISK = ep.OUT + r'\sites-sd.qcow2'
LINK = 7309
plain = subprocess.Popen


def through(raw, words, script=S + r'\card_web.py'):
    import through as t
    old = t.open_target
    t.open_target = lambda _t, _i, w: old(raw, 'HD2DATA.BIN', w)
    if t.run(script, 'E:\\card\\ROOTFS.HFS', words):
        sys.exit('step failed')


def card(keep=True):
    import bt_emu as e
    import overlay_card as oc
    c = oc.install(ep.RAW)
    q = ep.Qcow(W + r'\switches\out\emu\en.qcow2')
    for k in range(-(-q.size // 65536)):
        if q.where(k):
            q.seek(k * 65536)
            d = q.read(65536)
            c.d.update((k * 128 + i, d[512 * i:512 * i + 512]) for i in range(128))
    q.close()
    P = ep.pc_side(c)
    ep.hide_save(c)
    P.create(P.Place(ep.RAW), 320, True)
    if not keep:
        for words in ([], ['--write'], []):
            through(ep.RAW, words)
        through(ep.RAW, ['--write'], S + r'\test\put_db.py')
        for words in ([], ['--write'], [], ['--tls'], ['--tls', '--write'], ['--tls']):
            print(words)
            through(ep.RAW, words)
        return
    for words in (['--no-bookmarks'], ['--no-bookmarks', '--write'], ['--no-bookmarks']):
        through(ep.RAW, words)
    e.qcow2(ep.DISK, ep.RAW, c.d, c.size)
    sys.exit(ep.persist_py('check'))


def call(*a):
    return subprocess.run([sys.executable, '-B', __file__] + list(a), capture_output=True, text=True).stdout


ROWS = (('qwertyuiop', 24, 48, 492), ('asdfghjkl', 48, 48, 582), ('zxcvbnm', 96, 48, 672), ('./', 160, 80, 762), (' ', 240, 0, 762))


def typed(text):
    for ch in text:
        for row, x, step, y in ROWS:
            if ch in row:
                call('tap', str(x + step * row.index(ch)), str(y), '400')
                time.sleep(2)


class Idle(plain):
    def __init__(self, argv, *a, **k):
        if isinstance(argv, list) and '-nic' in argv:
            nic = 'user,model=bcm4329,restrict=on'
            assert argv.count(nic) == 1, 'the network option looks different'
            argv = ['socket,model=bcm4329,connect=127.0.0.1:%d' % LINK if x == nic else x for x in argv if x != '-snapshot']
            k['creationflags'] = k.get('creationflags', 0) & ~0x60 | 0x4000
        super().__init__(argv, *a, **k)


def main():
    a = sys.argv[1:]
    if not a:
        sys.exit(__doc__)
    if a[0] == 'card':
        return card()
    if a[0] == 'try':
        return card(False)
    if a[0] == 'step':
        ep.pc_side()
        return through(ep.DISK, a[1:])
    if a[0] == 'net':
        p = plain([sys.executable, '-B', W + r'\web-speed\test\net2.py', str(LINK), ep.OUT + r'\net.log'], creationflags=0x4000 | 0x08000000 | 0x200)
        print('net2.py is process', p.pid)
    elif a[0] == 'serial':
        sys.exit(subprocess.call([sys.executable, W + r'\qemu\serial-cmd.py', '--port', '5569'] + a[1:]))
    elif a[0] == 'log':
        want = re.compile(a[1] if len(a) > 1 else r'LEOCRASH|panic|leo-tls|MobileSafari|jetsam|killed|dyld', re.I)
        for line in open(W + r'\qemu\run-9\usb-serial.log', encoding='latin-1').read().splitlines():
            if want.search(line):
                print(line[:300])
    elif a[0] == 'home':
        print(call('wait-lit', '900'))
        time.sleep(5)
        print(call('drag', '60', '715', '430', '715', '900'))
        time.sleep(8)
        call('shot', ep.OUT + r'\s.png')
    elif a[0] == 'type':
        typed(a[1])
    elif a[0] == 'open':
        for x, y, w in ((150, 95, 8), (348, 95, 4)):
            call('tap', str(x), str(y), '200')
            time.sleep(w)
        typed(a[1])
        call('tap', '420', '762', '200')
    else:
        import bt_emu as e
        e.N, e.OUT, e.DISK = 9, ep.OUT, ep.DISK
        subprocess.Popen = Idle
        e.emulator(a)


if __name__ == '__main__':
    main()
