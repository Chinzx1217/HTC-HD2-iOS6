"""emu_share.py card             out\\share-sd.qcow2 = an emulator card (HD2_FROM, only read) + tools\\card_share.py;
                              a card with HD2DATA.BIN gets it there, through storage2\\through.py
emu_share.py run KERNEL [ARGS]   emulator 3, hidden, BelowNormal; what the guest writes stays on the overlay. The phone's port 8080 is 127.0.0.1:8180 here,
                              nothing goes out
emu_share.py CMD ...            any hd2.py command: shot tap drag key hmp status quit
emu_share.py serial WAIT "CMD" ...   debug monitor
Slot 3 needs out\\EMU3.lock with the word wifishare in it."""
import ctypes
import os
import re
import runpy
import subprocess
import sys

sys.dont_write_bytecode = True
S = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.path.dirname(S)
OUT, RAW, N = S + r'\out', W + r'\qemu\sd\virtual-sd.img', 3
DISK = OUT + r'\share-sd.qcow2'
PHONE = os.environ.get('HD2_FROM') or W + r'\switches\out\emu\en.qcow2'
os.environ.update(HD2_ARCHIVE=os.path.dirname(W), HD2_QEMU='X:/qemu/bin/qemu-system-arm-pair2.exe', HD2_GL_SLOT='3',
                  HTCLEO_BT_DEVICE='3', HTCLEO_BT_LOG=OUT.replace('\\', '/') + '/bt.log')
sys.path[:0] = [W + r'\cydia\tools', W + r'\gpu-gl\test', W + r'\bt-rootfs\tools', W + r'\wifi-panel\tools', W + r'\tools', W + r'\music', W + r'\storage2', 'X:/qemu']


def card(step):
    import bt_emu as e
    import emu_persist as ep
    import fatfile
    import overlay_card as oc
    import rootfs_patch as rp
    c = oc.install(RAW)
    rp.qemu_running = lambda: False                 # all of it is in memory
    fatfile.open = lambda path, mode='rb': oc.View(c, '+' in mode)

    def opened(_target, _inner, writable):
        if stays:
            return through.open_target(RAW, 'HD2DATA.BIN', writable)
        f = fatfile.FatFile(RAW, 'ios6/ROOTFS.HFS', writable)
        return f, f.size
    rp.open_target = opened
    q = ep.Qcow(PHONE)
    for k in range(-(-q.size // 65536)):
        if q.where(k):
            q.seek(k * 65536)
            d = q.read(65536)
            c.d.update((k * 128 + i, d[512 * i:512 * i + 512]) for i in range(128))
    q.close()
    import persist
    import through
    persist.open = lambda path, mode='rb': oc.View(c, '+' in mode)
    try:
        fatfile.FatFile(RAW, 'ios6/HD2DATA.BIN')
        stays = True
    except Exception as x:
        print('not there:', x)
        stays = False
    print('the card has HD2DATA.BIN' if stays else 'the card has no HD2DATA.BIN')
    sys.argv = [step, 'E:\\card\\ROOTFS.HFS', '--write']      # a name only: all goes to the overlay in memory
    try:
        runpy.run_path(step, run_name='__main__')
    except SystemExit as x:
        if x.code:
            sys.exit('step failed: %s' % x.code)
    os.makedirs(OUT, exist_ok=True)
    e.qcow2(DISK, RAW, c.d, c.size)


def run(words):
    import bt_emu as e
    plain = subprocess.Popen

    class Kept(plain):
        def __init__(self, argv, *args, **k):
            if isinstance(argv, list):
                argv = [x + ',hostfwd=tcp:127.0.0.1:8180-:8080' if x.startswith('user,model=bcm4329') else x for x in argv if x != '-snapshot']
            if k.get('creationflags', 0) & 0x60:
                k['creationflags'] = k['creationflags'] & ~0x60 | 0x4000
            super().__init__(argv, *args, **k)
    subprocess.Popen = Kept
    e.N, e.OUT, e.DISK = N, OUT, DISK
    e.emulator(words)


a = sys.argv[1:]
if not a:
    sys.exit(__doc__)
if a[0] == 'card':
    ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x4000)
    card(S + r'\tools\card_share.py')
elif a[0] == 'serial':
    sys.exit(subprocess.call([sys.executable, W + r'\qemu\serial-cmd.py', '--port', str(5560 + N), '--wait', a[1]] + a[2:]))
else:
    if not os.path.exists(W + r'\out\EMU3.lock') or 'wifishare' not in open(W + r'\out\EMU3.lock').read():
        sys.exit('out\\EMU3.lock first')
    run(a)
