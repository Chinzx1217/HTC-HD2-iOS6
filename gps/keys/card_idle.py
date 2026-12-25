"""card_idle.py TARGET [--names] [--write]   lets Apple's locationd end 3 s after its start / after its last client, so that the next one reads the
settings our daemon has added (NmeaDeviceName ...). Changes one file in ios6\\ROOTFS.HFS:
/private/var/mobile/Library/Preferences/com.apple.locationd.plist gets AutoShutdownDelay=3; everything else in it stays.

Why: locationd runs from the first second of a start, reads its settings once, and as "N88" it has no idle time of its own (1491.92: 0x3640, 0x8ab04).
Our daemon adds the names seconds later, so the running locationd never knows our receiver.
--names  adds NmeaDeviceName and NmeaHorizontalAccuracy here too: then the very first locationd already opens the receiver, at every start of the
         phone and without any app. Only for a comparison in the emulator; refused on a drive.
TARGET = the mounted card like G:, or a bare ROOTFS.HFS. Without --write: plan and check only. On a drive --write needs HD2_UNDO=FILE, a new file:
the old bytes go there, tools\\undo.py puts them back (before anything else is written to the card). Everything written is read back.
Never writes while HD2DATA.BIN is there. NOT FOR THE PHONE before the emulator test (RELEASED)."""
import ctypes
import os
import plistlib
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path[:0] = [W + r'\hd2-settings\next\tools', W + r'\music']
from grow import Grow, check  # noqa: E402
from hfs_add import Refused, rp  # noqa: E402

RELEASED = False
FOLDER = '/private/var/mobile/Library/Preferences'
FILE = FOLDER + '/com.apple.locationd.plist'
JOB = '/System/Library/LaunchDaemons/com.apple.locationd.plist'
IDLE = {'AutoShutdownDelay': 3}
NAMES = {'NmeaDeviceName': '/dev/cu.leogps', 'NmeaHorizontalAccuracy': 30}
MOBILE = 501


def stop(text):
    sys.exit('STOP: %s; nothing written' % text)


def main():
    args = sys.argv[1:]
    if not args or args[0].startswith('-') or set(args[1:]) - {'--write', '--names'}:
        sys.exit(__doc__)
    disk, write, add = args[0].rstrip('\\'), '--write' in args, dict(IDLE)
    if '--names' in args:
        add.update(NAMES)
    if len(disk) == 2:
        if not os.path.isfile(disk + r'\XNUNEW\zImage'):
            stop('this is not the HD2 card')
        if '--names' in args:
            stop('--names is only for the emulator')
        if write and not RELEASED:
            stop('this step is not released, the emulator test is missing')
        if write and (os.path.exists(disk + r'\ios6\HD2DATA.BIN') or os.path.exists(disk + r'\HD2DATA.BIN')):
            stop('HD2DATA.BIN is there')
        if write and not os.environ.get('HD2_UNDO'):
            stop('--write needs HD2_UNDO=FILE, a file that does not exist yet')
        image = disk + r'\ios6\ROOTFS.HFS'
    elif disk.upper().endswith('.HFS'):
        image = disk
        if write and '\\RUN55\\' in os.path.abspath(disk).upper():
            stop('RUN55 is read-only')
    else:
        stop('TARGET is a drive or a ROOTFS.HFS')
    if write and os.environ.get('HD2_UNDO') and 'HD2_REHEARSED' not in os.environ and os.path.exists(os.environ['HD2_UNDO']):
        stop('HD2_UNDO exists already')
    f, _size = rp.open_target(image, None, False)
    try:
        c = Grow(f)
        if not c.look(JOB):
            stop('locationd is not switched on on this card (compass\\card_compass.py)')
        if not c.look(FOLDER):
            stop('no folder ' + FOLDER)
        there = bool(c.look(FILE))
        old = plistlib.loads(c.v.read_file(FILE)) if there else {}
        if not isinstance(old, dict):
            stop('not the expected settings file')
        want = {**old, **add}
        if want == old:
            print('already installed' + (', nothing written' if write else ''))
            return
        data = plistlib.dumps(want, fmt=plistlib.FMT_BINARY)
        if there:
            c.put(FILE, data)
        else:
            c.file(FILE, data, MOBILE, MOBILE, 0o644)
        c.finish()
        v = c.plan()
        n = check(c, v)
        assert plistlib.loads(v.read_file(FILE)) == want
    except (Refused, FileNotFoundError) as e:
        stop(e)
    finally:
        f.close()
    print('PLAN OK: file %s, names in it: %s; %d writes, %d into free blocks; catalog checked, %d records'
          % ('changed' if there else 'new', ', '.join(sorted(want)), len(c.writes), len(c.fresh), n))
    if not write:
        return
    g, _size = rp.open_target(image, None, True)
    c.commit(g)
    g.close()
    f, _size = rp.open_target(image, None, False)
    for at, new in c.fresh + c.writes:
        f.seek(at)
        assert f.read(len(new)) == new, 'READ BACK DIFFERS at %d' % at
    f.close()
    print('WRITTEN AND READ BACK OK; undo journal:', os.environ.get('HD2_UNDO', 'none'))


main()
