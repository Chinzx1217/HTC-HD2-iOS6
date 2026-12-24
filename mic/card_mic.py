"""card_mic.py TARGET [--old] [--write]   TARGET = the mounted card like G:, a ROOTFS.HFS, or the emulator's card image.
The sound plug-in that reads the microphone (mic\\out\\null) in place of the one that only gives silence
(audio-hal\\out\\null, 10F73CC0...). --old puts the silent one back. Only that file's own blocks and its size field
change; any other plug-in on the card is refused. Without --write: check only, nothing changes.
On a card --write needs HD2_UNDO=FILE (new file): the old bytes go there first; tools\\undo.py FILE ROOTFS.HFS --write puts them back.
Works with every kernel: without leo_mic=8000|16000 the new plug-in gives silence too. It also lowers the free space that
the recorder in mediaserverd asks for (160 MB or more, our root volume has less), and tells VirtualAudio a dB range for
the microphone: without it iOS refuses every route with a microphone and a recording stops at once."""
import hashlib
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True
sys.path[:0] = [W + r'\wifi-panel\tools']
import hfs  # noqa: E402
import rootfs_patch as rp  # noqa: E402

FILE = '/Library/Audio/Plug-Ins/HAL/NullHALPlugin.pdev/NullHALPlugin'
SILENT = (W + r'\audio-hal\out\null\NullHALPlugin.pdev\NullHALPlugin', '10f73cc063851f86cb1fc6c0d6b9ec472fd844c4d0300abb16bbab954dc8d1f4')
MIC = (W + r'\mic\out\null\NullHALPlugin.pdev\NullHALPlugin', 'd516c56570999cdbabb092d205fc588624d337a61471ae797862c6658ef962ca')
MIC_OLD = ('81d0c044b9781f2726862cedc91169b55dc7fdc0a305f8a4a57ba982057b0169',   # without the recorder's reserve
           'cc8a3c2d8dddc70674ed64b227b20ac77d352a7a25a7b9d42fcf5ce9082a8583')   # without the microphone's dB range

if len(sys.argv) < 2:
    sys.exit(__doc__)
disk, write = sys.argv[1].rstrip('\\'), '--write' in sys.argv
source, was = (SILENT, MIC) if '--old' in sys.argv else (MIC, SILENT)
with open(source[0], 'rb') as f:
    new = f.read()
if hashlib.sha256(new).hexdigest() != source[1]:
    sys.exit('the plug-in on the PC is another build than this script knows; nothing done')
if len(disk) == 2:
    if not os.path.isfile(disk + r'\XNUNEW\zImage'):
        sys.exit('this is not the HD2 card')
    where = (disk + r'\ios6\ROOTFS.HFS', None)
    if write and (not os.environ.get('HD2_UNDO') or os.path.exists(os.environ['HD2_UNDO'])):
        sys.exit('set HD2_UNDO to a new file first')
else:
    where = (disk, None if disk.endswith('.HFS') else 'ios6/ROOTFS.HFS')
if write and where[1] and rp.qemu_running():
    sys.exit('a qemu-system process is running: not touching its SD image')
f, _size = rp.open_target(*where, write)
v = hfs.Volume(f)
rec = v.lookup(FILE)
fork = v.data_fork(rec)
old, room = fork.read(), fork.blocks * v.bs
have = hashlib.sha256(old).hexdigest()
print('on the card %s, new %s' % (have[:16], source[1][:16]))
if have == source[1]:
    print('already there, nothing to do')
    sys.exit(0)
if have not in (was[1],) + MIC_OLD:
    sys.exit('the plug-in on the card is not the expected %s; nothing written' % was[1][:16])
if len(new) > room:
    sys.exit('too large')
if not write:
    print('CHECK OK')
    sys.exit(0)
padded, pos = new + bytes(room - len(new)), 0
for a, n in fork.extents:
    f.seek(a * v.bs)
    f.write(padded[pos:pos + n * v.bs])
    pos += n * v.bs
f.seek(v.catalog_image_offset(rec['catalog_pos'] + 88))
f.write(len(new).to_bytes(8, 'big'))
f.close()
f, _size = rp.open_target(*where, False)
if hfs.Volume(f).read_file(FILE) != new:
    sys.exit('READ BACK DIFFERS')
print('WRITTEN')