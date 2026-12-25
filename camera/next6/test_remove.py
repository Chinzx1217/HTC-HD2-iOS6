"""test_remove.py CARD.qcow2   takes leo-camera.dylib off a test card and puts it on again, with next\\tools\\card_lib.py, in memory only.
CARD.qcow2 = the card of the rehearsal of OPENING-1225-5 (all steps, the Mobile Data page behind the camera). No file is written, no drive touched."""
import ctypes
import hashlib
import os
import runpy
import sys

sys.dont_write_bytecode = True
ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x4000)
N = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(N))
RAW, TOOL, LIB = W + r'\qemu\sd\virtual-sd.img', W + r'\camera\next\tools\card_lib.py', '/usr/lib/leo-camera.dylib'
os.environ.setdefault('HD2_ARCHIVE', os.path.dirname(W))
sys.path[:0] = [W + r'\cydia\tools', W + r'\bt-rootfs\tools', W + r'\wifi-panel\tools', W + r'\tools', W + r'\music', 'X:/qemu']
import emu_persist as ep  # noqa: E402
import fatfile  # noqa: E402
import hfs  # noqa: E402
import overlay_card as oc  # noqa: E402
import rootfs_patch as rp  # noqa: E402

real = rp.open_target
card = oc.install(RAW)
rp.open_target = real                                      # the tool's own way in, on the view below
rp.qemu_running = lambda: False
rp.storage_there = lambda *a: False                         # the card of the rehearsal has the storage already; the phone's has not
fatfile.open = lambda path, mode='rb': oc.View(card, '+' in mode)
q = ep.Qcow(sys.argv[1])
for t, at in enumerate(q.l1):
    for i in range(8192 if at else 0):
        c = t * 8192 + i
        if c * 65536 < card.size and q.where(c):
            q.seek(c * 65536)
            d = q.read(65536)
            for s in range(len(d) // 512):
                card.d[c * 128 + s] = d[s * 512:s * 512 + 512]


def volume():
    v = hfs.Volume(fatfile.FatFile(RAW, 'ios6/ROOTFS.HFS'))
    out = {}
    for k, r in v.records().items():
        out[k] = hashlib.sha256(r['raw']).hexdigest()
    return v, out


def step(*words):
    keep, sys.argv = sys.argv, ['card_lib.py', RAW, *words]
    try:
        runpy.run_path(TOOL, run_name='__main__')
    except SystemExit as x:
        if x.code:
            return str(x.code)
    finally:
        sys.argv = keep
    return ''


v, first = volume()
folder = v.lookup('/usr/lib')
key = (folder['cnid'], 'leo-camera.dylib')
data = v.read_file(LIB)
print('on the card before:', len(data), hashlib.sha256(data).hexdigest())
free = v.free_blocks
assert not step('--remove', '--write')
v, now = volume()
gone, changed = set(first) - set(now), {k for k in now if now[k] != first.get(k)}
print('gone:', gone, 'changed:', changed, 'free blocks', free, '->', v.free_blocks)
assert gone == {key} and changed <= {(folder['parent'], folder['name'])} and v.free_blocks == free + 12
assert step('--remove') == 'not installed, nothing to remove'
assert not step('--write')
v, again = volume()
assert v.read_file(LIB) == data and set(again) == set(first) and v.free_blocks == free
print('OK: taken off, nothing else changed; put on again')
