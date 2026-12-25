"""card_gps.py TARGET [--write]   lets Apple's locationd find our GPS receiver from its first start. Two files in ios6\\ROOTFS.HFS:
  /usr/lib/leo-wifiloc.dylib   gives locationd a line it can keep open, and opens the receiver only while a program asks for the place (src\\gps_gate.h).
                               Its Wi-Fi half does nothing here: it waits for the switch "Wi-Fi Location" that only card_loc.py brings
  /private/var/mobile/Library/Preferences/com.apple.locationd.plist   gets NmeaDeviceName and NmeaHorizontalAccuracy; everything else in it stays
Needs a kernel with leo_gps=1, leo_compass=1 and the library's loader (B13loc and later; leo_wifiloc is on by itself).

Why: locationd starts with the phone and reads its settings once (1491.92: 0x8ab04). Our daemon adds the names seconds later, so the running
locationd never knew our receiver. With the names alone it opens the receiver at every start and never lets go; so both belong together.
TARGET = the mounted card like G:, or a bare ROOTFS.HFS. Without --write: plan and check only. On a drive --write needs HD2_UNDO=FILE, a new file:
the old bytes go there, tools\\undo.py puts them back (before anything else is written to the card). Everything written is read back.
Never writes while HD2DATA.BIN is there. On a drive only with the library that passed the emulator (TESTED)."""
import ctypes
import hashlib
import os
import plistlib
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path[:0] = [W + r'\hd2-settings\next\tools', W + r'\music']
from grow import Grow, check  # noqa: E402
from hfs_add import Refused, rp  # noqa: E402

TESTED = 'd39d313a7ae14dcda4b98be0efe560a351095a1ed7f1228ca0c45f21c35c527b'            # SHA-256 of the library that passed the emulator
FOLDER = '/private/var/mobile/Library/Preferences'
FILE = FOLDER + '/com.apple.locationd.plist'
JOB = '/System/Library/LaunchDaemons/com.apple.locationd.plist'
NAMES = {'NmeaDeviceName': '/dev/cu.leogps', 'NmeaHorizontalAccuracy': 30}
MOBILE = 501
LIB, LIB_FILE = '/usr/lib/leo-wifiloc.dylib', W + r'\gps\assist\out\leo-wifiloc%s.dylib' % os.environ.get('GPS_SAY', '')      # -say: emulator only, never TESTED


def stop(text):
    sys.exit('STOP: %s; nothing written' % text)


def main():
    args = sys.argv[1:]
    if not args or args[0].startswith('-') or set(args[1:]) - {'--write'}:
        sys.exit(__doc__)
    disk, write = args[0].rstrip('\\'), '--write' in args
    with open(LIB_FILE, 'rb') as g:
        lib = g.read()
    passed = hashlib.sha256(lib).hexdigest() == TESTED
    if not passed and not os.environ.get('GPS_SAY'):          # also through into_storage.py, which hands over the bare image; GPS_SAY names an emulator library
        stop('leo-wifiloc.dylib is not the one that passed the emulator')
    if len(disk) == 2:
        if not os.path.isfile(disk + r'\XNUNEW\zImage'):
            stop('this is not the HD2 card')
        if not passed:
            stop('leo-wifiloc.dylib is not the one that passed the emulator')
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
        want = {**old, **NAMES}
        has = c.v.read_file(LIB) if c.look(LIB) else None
        if want == old and has == lib:
            print('already installed' + (', nothing written' if write else ''))
            return
        data = plistlib.dumps(want, fmt=plistlib.FMT_BINARY)
        if has is None:
            c.file(LIB, lib, 0, 0, 0o755)
        elif has != lib:
            c.put(LIB, lib)
        if want == old:
            pass
        elif there:
            c.put(FILE, data)
        else:
            c.file(FILE, data, MOBILE, MOBILE, 0o644)
        c.finish()
        v = c.plan()
        n = check(c, v)
        assert plistlib.loads(v.read_file(FILE)) == want and v.read_file(LIB) == lib
    except (Refused, FileNotFoundError) as e:
        stop(e)
    finally:
        f.close()
    print('PLAN OK: library %s, settings file %s, names in it: %s; %d writes, %d into free blocks; catalog checked, %d records'
          % ('new' if has is None else 'changed' if has != lib else 'stays', 'changed' if there else 'new', ', '.join(sorted(want)), len(c.writes), len(c.fresh), n))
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
