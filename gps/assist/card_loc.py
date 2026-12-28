"""card_loc.py TARGET [--write]   Wi-Fi Location and the orbit data program onto the card, in one step:
  /usr/lib/leo-wifiloc.dylib   scans of our Wi-Fi driver for Apple's locationd (needs a kernel with leo_wifiloc: B13loc and later)
  the page "HTC HD2" with the switch "Wi-Fi Location" (off until somebody switches it on), over 524FA74C or over the page with Mobile Data
  /usr/sbin/leo-xtra           lies there unused until a daemon with gps\\xtra\\apply_daemon.py and a kernel with leo_gps=5 are there too
TARGET = the mounted card like G:, or a bare ROOTFS.HFS.  Without --write: plan and check only. Daemon and kernel are not touched.
On a drive --write needs HD2_UNDO=FILE, a new file: the old bytes go there, tools\\undo.py puts them back (before anything else is written
to the card). Everything written is read back. Never writes while HD2DATA.BIN is there. NOT FOR THE PHONE before the emulator test."""
import ctypes
import hashlib
import json
import os
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
G = os.path.dirname(HERE)
W = os.path.dirname(G)
sys.path[:0] = [W + r'\hd2-settings\next\tools', W + r'\music']
from grow import Grow, check  # noqa: E402
from hfs_add import Refused, rp  # noqa: E402

BUNDLE = '/System/Library/PreferenceBundles/HD2Settings.bundle'
LIB, XTRA, PROGRAM = '/usr/lib/leo-wifiloc.dylib', '/usr/sbin/leo-xtra', BUNDLE + '/HD2Settings'
JOB = '/System/Library/LaunchDaemons/com.apple.locationd.plist'
LANGUAGES = ('English', 'Japanese', 'zh_CN', 'zh_TW')
PAGES = {'524fa74c37c9': 'page-plain', '6b7d7c5da5ec': 'page-cell'}      # the page on the card -> the one that goes over it
KEEP_FREE = 512


def stop(text):
    sys.exit('STOP: %s; nothing written' % text)


def sha(b):
    return hashlib.sha256(b).hexdigest()


def files(kind):
    r = {LIB: r'\assist\out\leo-wifiloc.dylib', XTRA: r'\xtra\out\leo-xtra', PROGRAM: '\\' + kind + r'\out\panel\HD2Settings.bundle\HD2Settings'}
    r.update({BUNDLE + '/%s.lproj/HD2Settings.strings' % x: '\\' + kind + r'\out\panel\HD2Settings.bundle\%s.lproj\HD2Settings.strings' % x for x in LANGUAGES})
    return r


def main():
    args = sys.argv[1:]
    if not args or args[0].startswith('-') or set(args[1:]) - {'--write'}:
        sys.exit(__doc__)
    disk, write = args[0].rstrip('\\'), '--write' in args
    with open(HERE + r'\TESTED.json') as f:
        tested = json.load(f)
    data = {}
    for kind in PAGES.values():
        data[kind] = {}
        for path, name in files(kind).items():
            with open(G + name, 'rb') as f:
                data[kind][path] = f.read()
            if sha(data[kind][path]) != tested.get(name):
                stop(name + ' is not the file that was tested')
    if len(disk) == 2:
        if not os.path.isfile(disk + r'\XNUNEW\zImage'):
            stop('this is not the HD2 card')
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
        for want in data.values():
            if all(c.look(p) and c.v.read_file(p) == b for p, b in want.items()):
                print('already installed' + (', nothing written' if write else ''))
                return
        page = sha(c.v.read_file(PROGRAM))[:12] if c.look(PROGRAM) else ''
        if page not in PAGES:
            stop('the page on the card is not one this was made over (%s)' % (page[:8].upper() or 'none'))
        if c.look(XTRA):
            stop(XTRA + ' is on the card already and this step is not complete')
        want = data[PAGES[page]]
        if c.look(LIB) and c.v.read_file(LIB) != want[LIB]:      # keys\card_gps.py brings the same library
            stop(LIB + ' is on the card in another version')
        for p, b in want.items():
            if p in (LIB, XTRA) and not c.look(p):
                c.file(p, b, 0, 0, 0o755)
            elif c.v.read_file(p) != b:
                c.put(p, b)
        if c.free < KEEP_FREE:
            stop('only %d free blocks would be left' % c.free)
        c.finish()
        v = c.plan()
        n = check(c, v)
        assert all(v.read_file(p) == b for p, b in want.items())
    except (Refused, FileNotFoundError) as e:
        stop(e)
    finally:
        f.close()
    print('PLAN OK over page %s: %d new entries, moved to new blocks: %s; %d writes, %d KB into free blocks; catalog checked, %d records; %d blocks stay free'
          % (page[:8].upper(), len(c.made), ', '.join(c.moved) or 'none', len(c.writes), sum(len(b) for _o, b in c.fresh) >> 10, n, c.free))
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
