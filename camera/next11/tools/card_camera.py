"""card_camera.py TARGET [--old] [--write]   /usr/lib/leo-camera.dylib with the faster preview that no longer closes after a stall (next10b) and pictures from the chip (next11, needs the kernel with it) in place of the one of 28 Dec 10:34 (EC2F98C8) or 25 Dec (BAE9D7D1):
colours by tables, picture memory used again, every 150 pictures one line in the log with the real speed. The picture is the same point for point (same_test.py).
One file, nothing else. It works with every kernel that has leo_camera=1 (faster still with B25); no new boot word, no hash in the kernel.
TARGET = the mounted card like G:, or a bare ROOTFS.HFS. With HD2DATA.BIN:  cell\\calls\\card\\into_storage.py run camera\\next11\\tools\\card_camera.py TARGET [--write]
(HD2_UNDO=FILE, a new file).   --old: the library of before again, as an ordinary write that also works after the phone has run
(music\\ios6\\tools\\wayback.py; HD2_OLD=FOLDER takes the file kept at the writing)."""
import os
import sys

sys.dont_write_bytecode = True
NEXT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.path.dirname(os.path.dirname(NEXT))
sys.path[:0] = [W + r'\cell\calls\ios', W + r'\music', W + r'\music\ios6\tools']
import steps as s  # noqa: E402
import wayback  # noqa: E402

FILE = '/usr/lib/leo-camera.dylib'
NEW = 'e07ebbc34aa969195448daec6d0748101cd68d394479b13c928d25dcdd5c00fd'
KNOWN = ('4aa637d25edb8420', 'ca1f3cb700a3714e', '304de5700232da1b', 'ec2f98c86e4a3bfb', 'bae9d7d19bf1f0cc')    # next10 and the builds of 28 Dec 10:34 and 25 Dec, first 16 digits


def plan(c, args):
    with open(NEXT + r'\out\leo-camera.dylib', 'rb') as f:
        new = f.read()
    if s.sha(new) != NEW:
        s.stop('camera\\next11\\out\\leo-camera.dylib is not the checked build')
    if not c.look(FILE):
        s.stop('no leo-camera.dylib on this card: card_lib.py puts it there')
    there = c.v.read_file(FILE)
    print('leo-camera.dylib on the card %s, new %s' % (s.sha(there)[:16], NEW[:16]))
    if there != new and s.sha(there)[:16] not in KNOWN:
        s.stop('the leo-camera.dylib on this card is one I do not know')
    if '--old' in args:
        return wayback.back(c, [FILE], {FILE: KNOWN}, s.stop)
    if there == new:
        return None
    wayback.keep(c, args, [FILE])
    c.put(FILE, new)
    return 'leo-camera.dylib with the faster preview'


if __name__ == '__main__':
    s.run(__doc__, plan, ('--old',))