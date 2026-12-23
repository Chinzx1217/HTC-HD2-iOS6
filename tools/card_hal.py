"""card_hal.py TARGET [--write]   TARGET = the mounted card like G:, a ROOTFS.HFS, or the emulator's card image.
Puts audio-hal\\out\\null\\NullHALPlugin.pdev\\NullHALPlugin (the HD2 sound plug-in) in place of the
version that is on the card now. Only that file's own blocks and its size field change; the file on the
card must be one of ours. Without --write nothing is changed. HD2_UNDO=FILE keeps the old bytes."""
import hashlib
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path[:0] = [W + r'\wifi-panel\tools']
import hfs  # noqa: E402
import rootfs_patch as rp  # noqa: E402

FILE = '/Library/Audio/Plug-Ins/HAL/NullHALPlugin.pdev/NullHALPlugin'
disk, write = sys.argv[1].rstrip('\\'), '--write' in sys.argv
if len(disk) == 2:
    if not os.path.isfile(disk + r'\XNUNEW\zImage'):
        sys.exit('this is not the HD2 card')
    where = (disk + r'\ios6\ROOTFS.HFS', None)
else:
    where = (disk, None if disk.endswith('.HFS') else 'ios6/ROOTFS.HFS')
if write and where[1] and rp.qemu_running():
    sys.exit('a qemu-system process is running: not touching its SD image')
new = open(W + r'\audio-hal\out\null\NullHALPlugin.pdev\NullHALPlugin', 'rb').read()
f, _size = rp.open_target(*where, write)
v = hfs.Volume(f)
rec = v.lookup(FILE)
fork = v.data_fork(rec)
old, room = fork.read(), fork.blocks * v.bs
print('on the card %s, new %s' % (hashlib.sha256(old).hexdigest()[:16], hashlib.sha256(new).hexdigest()[:16]))
if old == new:
    sys.exit('already there')
if b'IOS6LeoAudio' not in old:
    sys.exit('the plug-in on the card is not ours; nothing written')
if len(new) > room:
    sys.exit('too large')
if not write:
    sys.exit('CHECK OK')
padded, pos = new + bytes(room - len(new)), 0
for a, n in fork.extents:
    f.seek(a * v.bs)
    f.write(padded[pos:pos + n * v.bs])
    pos += n * v.bs
f.seek(v.catalog_image_offset(rec['catalog_pos'] + 88))
f.write(len(new).to_bytes(8, 'big'))
f.close()
f, _size = rp.open_target(*where, False)
print('WRITTEN' if hfs.Volume(f).read_file(FILE) == new else 'READ BACK DIFFERS')
