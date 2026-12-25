"""wifiloc_emu.py card FROM.qcow2   out\\emu\\wifiloc-sd.qcow2 = that test card (only read) + locationd switched on if it is not + our library + the switch
                                  "Wi-Fi Location" on, as the page would store it
wifiloc_emu.py run KERNEL ["ARGS"] | serial "CMD" ... | shot F | tap X Y | drag ... | key K | status | quit     as in bt_emu.py
HD2_GL_SLOT = slot (default 5), only when its owner has given it. Hidden, idle, no sound; what the guest writes is thrown away (-snapshot).
Networks: the emulator's own made-up ones; its network has no way to the internet (restrict=on), so nothing can reach Apple from here."""
import ctypes
import os
import plistlib
import runpy
import subprocess
import sys

sys.dont_write_bytecode = True
A = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.path.dirname(os.path.dirname(A))
OUT, RAW = A + r'\out\emu', W + r'\qemu\sd\virtual-sd.img'
DISK = OUT + r'\wifiloc-sd.qcow2'
N = int(os.environ.setdefault('HD2_GL_SLOT', '5'))
os.environ.setdefault('HD2_ARCHIVE', os.path.dirname(W))
os.environ.setdefault('HD2_QEMU', 'X:/qemu/bin/qemu-system-arm-gpu.exe')
sys.path[:0] = [W + r'\cydia\tools', W + r'\bt-rootfs\tools', W + r'\wifi-panel\tools', W + r'\tools', W + r'\music', W + r'\hd2-settings\next\tools', 'X:/qemu']
ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
import bt_emu as e  # noqa: E402
JOB = '/System/Library/LaunchDaemons/com.apple.locationd.plist'
LIB = '/usr/lib/leo-wifiloc.dylib'
PAGE = '/private/var/mobile/Library/Preferences/org.htcleo.hd2settings.plist'


def make_card(source):
    import emu_persist as ep
    import fatfile
    import grow
    import hfs_add
    import overlay_card as oc
    import rootfs_patch as rp
    real = rp.open_target
    card = oc.install(RAW)
    rp.open_target, rp.qemu_running = real, lambda: False
    fatfile.open = lambda path, mode='rb': oc.View(card, '+' in mode)      # every script sees the overlay in memory only
    q = ep.Qcow(source)
    for t, at in enumerate(q.l1):
        for i in range(8192 if at else 0):
            c = t * 8192 + i
            if c * 65536 < card.size and q.where(c):
                q.seek(c * 65536)
                d = q.read(65536)
                for s in range(len(d) // 512):
                    card.d[c * 128 + s] = d[s * 512:s * 512 + 512]

    def look(path):
        c = hfs_add.Changes(fatfile.FatFile(RAW, 'ios6/ROOTFS.HFS'))
        return c.v.read_file(path) if c.look(path) else None

    def step(script):
        keep, sys.argv = sys.argv, [script, RAW, '--write']
        try:
            runpy.run_path(script, run_name='__main__')
        except SystemExit as x:
            if x.code:
                sys.exit('step failed: %s: %s' % (script, x.code))
        finally:
            sys.argv = keep
    print('locationd is', 'on' if look(JOB) else 'off', 'on', source)
    if not look(JOB):
        step(W + r'\compass\card_compass.py')
    step(A + r'\tools\card_wifiloc.py')
    assert look(LIB) == open(A + r'\out\leo-wifiloc.dylib', 'rb').read() and look(JOB)
    c = grow.Grow(fatfile.FatFile(RAW, 'ios6/ROOTFS.HFS'))
    there = c.look(PAGE)
    text = plistlib.dumps({**(plistlib.loads(c.v.read_file(PAGE)) if there else {}), 'WifiLocation': 1}, fmt=plistlib.FMT_BINARY)
    if there:
        c.put(PAGE, text)
    else:
        c.file(PAGE, text, 501, 501, 0o600)
    c.finish()
    grow.check(c, c.plan())
    c.commit(fatfile.FatFile(RAW, 'ios6/ROOTFS.HFS', True))
    assert plistlib.loads(look(PAGE))['WifiLocation'] == 1
    os.makedirs(OUT, exist_ok=True)
    e.qcow2(DISK, RAW, card.d, card.size)
    print('made', DISK, os.path.getsize(DISK))


a = sys.argv[1:]
if not a or a[0] == 'card' and len(a) != 2:
    sys.exit(__doc__)
if a[0] == 'card':
    make_card(a[1])
elif a[0] == 'serial':
    sys.exit(subprocess.call([sys.executable, W + r'\qemu\serial-cmd.py', '--port', str(5560 + N)] + a[1:]))
else:
    if a[0] == 'run' and not os.path.isfile(DISK):
        sys.exit('make the card first')
    plain = subprocess.Popen

    class Idle(plain):
        def __init__(self, argv, *args, **k):
            if k.get('creationflags', 0) & 0x20:
                k['creationflags'] = k['creationflags'] & ~0x20 | 0x40
            super().__init__(argv, *args, **k)
    subprocess.Popen = Idle
    e.N, e.OUT, e.DISK = N, OUT, DISK
    e.emulator(a)
