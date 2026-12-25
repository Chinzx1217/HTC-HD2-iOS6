"""card_wifiloc.py TARGET [--write]   NOT RELEASED. Puts gps\\assist\\out\\leo-wifiloc.dylib on the card as /usr/lib/leo-wifiloc.dylib (ios6\\ROOTFS.HFS).
Nothing else changes: locationd's start file stays Apple's. The library is used only by a kernel with gps\\assist\\tools\\patch_kernel.py in it;
with any other kernel the file just lies there. locationd has to be switched on (compass\\card_compass.py).
TARGET = the mounted card like G:, the emulator's card image, or a bare ROOTFS.HFS. Without --write: plan and check only.

--write on a drive is refused until RELEASED is True. It needs HD2_UNDO=FILE, a new file; tools\\undo.py puts the old bytes back."""
import os
import sys

sys.dont_write_bytecode = True
A = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.path.dirname(os.path.dirname(A))
sys.path[:0] = [W + r'\hd2-settings\next\tools', W + r'\music']
from grow import Grow, check  # noqa: E402
from hfs_add import Refused, rp  # noqa: E402

RELEASED = False
LIB, MADE = '/usr/lib/leo-wifiloc.dylib', A + r'\out\leo-wifiloc.dylib'
JOB = '/System/Library/LaunchDaemons/com.apple.locationd.plist'


def stop(text):
    sys.exit('STOP: %s; nothing written' % text)


def plan(f):
    c = Grow(f)
    if not c.look(JOB):
        raise Refused('locationd is not switched on on this card (compass\\card_compass.py)')
    want = {LIB: (open(MADE, 'rb').read(), 0o755)}
    for path, (data, mode) in want.items():
        if not c.look(path):
            c.file(path, data, 0, 0, mode)
        elif c.v.read_file(path) != data:
            c.put(path, data)
    c.finish()
    return c, want


def main():
    if len(sys.argv) < 2 or set(sys.argv[2:]) - {'--write'}:
        sys.exit(__doc__)
    disk, write = sys.argv[1].rstrip('\\'), '--write' in sys.argv
    if len(disk) == 2:
        if not os.path.isfile(disk + r'\XNUNEW\zImage'):
            stop('this is not the HD2 card')
        if write and not RELEASED:
            stop('this step is not released')
        if write and (not os.environ.get('HD2_UNDO') or os.path.exists(os.environ['HD2_UNDO'])):
            stop('--write needs HD2_UNDO=FILE, a file that does not exist yet')
        if write and os.path.exists(disk + r'\HD2DATA.BIN'):
            stop('permanent storage is on this card')
        where = (disk + r'\ios6\ROOTFS.HFS', None)
    elif disk.upper().endswith('.HFS'):
        where = (disk, None)
        if write and '\\RUN55\\' in os.path.abspath(disk).upper():
            stop('RUN55 is read-only')
    else:
        where = (disk, 'ios6/ROOTFS.HFS')
        if write and rp.qemu_running():
            stop('quit the emulator first')
    if not os.path.isfile(MADE):
        stop('build the library first (tools\\build.py)')
    f, _size = rp.open_target(*where, False)
    try:
        c, want = plan(f)
    except Refused as e:
        stop(e)
    v = c.plan()
    n = check(c, v)
    assert all(v.read_file(p) == d for p, (d, _m) in want.items())
    print('PLAN OK: %d writes, %d into free blocks; catalog checked, %d records' % (len(c.writes), len(c.fresh), n))
    nothing = not c.writes and not c.fresh
    if nothing:
        print('already there' + (', nothing written' if write else ''))
    if nothing or not write:
        return f.close()
    f.close()
    g, _size = rp.open_target(*where, True)
    c.commit(g)
    g.close()
    f, _size = rp.open_target(*where, False)
    for at, new in c.fresh + c.writes:
        f.seek(at)
        assert f.read(len(new)) == new, 'READ BACK DIFFERS at %d' % at
    print('WRITTEN AND READ BACK OK; undo journal:', os.environ.get('HD2_UNDO', 'none (image file)'))
    f.close()


main()
