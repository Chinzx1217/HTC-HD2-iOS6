"""card_cell.py TARGET [--write]   the iOS side of mobile data: /usr/sbin/leo-cell (new), leo-wifi-dhcp (daemon F2 + status bar + start of leo-cell)
and the page "HTC HD2" with "Mobile Data".
TARGET = the mounted card like G:, or a bare ROOTFS.HFS.  Without --write: plan and check only. No kernel in it: with a kernel without
kern.leocell, or without the boot argument leo_cell, everything is as before and the row is not shown.
Refused when the daemon or the page on the card is not one this was made over (daemon B12 check, D, E, F, F2; page B12 524FA74C).
On a drive --write needs HD2_UNDO=FILE, a new file: the old bytes go there, tools\\undo.py puts them back (before anything else is written
to the card). Everything written is read back. Never writes while HD2DATA.BIN is there. NOT FOR THE PHONE before the emulator test."""
import ctypes
import hashlib
import json
import os
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
IOS = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(IOS))
sys.path[:0] = [W + r'\hd2-settings\next\tools', W + r'\music']
from grow import Grow, check  # noqa: E402
from hfs_add import Refused, rp  # noqa: E402

BUNDLE = '/System/Library/PreferenceBundles/HD2Settings.bundle'
DAEMON, CELL = '/usr/local/libexec/leo-wifi-dhcp', '/usr/sbin/leo-cell'
LANGUAGES = ('English', 'Japanese', 'zh_CN', 'zh_TW')
FILES = {CELL: r'\out\leo-cell', DAEMON: r'\out\daemon\leo-wifi-dhcp', BUNDLE + '/HD2Settings': r'\out\panel\HD2Settings.bundle\HD2Settings'}
FILES.update({BUNDLE + '/%s.lproj/HD2Settings.strings' % x: r'\out\panel\HD2Settings.bundle\%s.lproj\HD2Settings.strings' % x for x in LANGUAGES})
DAEMONS = {'67b399d18130', '503d27e0fd6b', '721c446f7308', 'cdec27a23d3d', 'b8dc9a1e97fb'}
PAGES = {'524fa74c37c9'}
KEEP_FREE = 512


def stop(text):
    sys.exit('STOP: %s; nothing written' % text)


def sha(b):
    return hashlib.sha256(b).hexdigest()


def main():
    args = sys.argv[1:]
    if not args or args[0].startswith('-') or set(args[1:]) - {'--write'}:
        sys.exit(__doc__)
    disk, write = args[0].rstrip('\\'), '--write' in args
    with open(IOS + r'\TESTED.json') as f:
        tested = json.load(f)
    data = {}
    for path, name in FILES.items():
        with open(IOS + name, 'rb') as f:
            data[path] = f.read()
        if sha(data[path]) != tested.get(name):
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
    if write and os.environ.get('HD2_UNDO') and os.path.exists(os.environ['HD2_UNDO']):
        stop('HD2_UNDO exists already')
    f, _size = rp.open_target(image, None, False)
    try:
        c = Grow(f)
        same = {p for p in data if c.look(p) and c.v.read_file(p) == data[p]}
        if same == set(data):
            print('already installed' + (', nothing written' if write else ''))
            return
        if same - {p for p in data if p.endswith('.strings')}:
            stop('a part of this is on the card already')
        if c.look(CELL):
            stop(CELL + ' is there and is another one')
        for p, known in ((DAEMON, DAEMONS), (BUNDLE + '/HD2Settings', PAGES)):
            if sha(c.v.read_file(p))[:12] not in known:
                stop(p + ' on the card is not one this was made over')
        for p, b in data.items():
            if p == CELL:
                c.file(p, b, 0, 0, 0o755)
            elif p not in same:
                c.put(p, b)
        if c.free < KEEP_FREE:
            stop('only %d free blocks would be left' % c.free)
        c.finish()
        n = check(c, c.plan())
    except (Refused, FileNotFoundError) as e:
        stop(e)
    finally:
        f.close()
    print('PLAN OK: %d new entries, moved to new blocks: %s; %d writes, %d KB into free blocks; catalog checked, %d records; %d blocks stay free'
          % (len(c.made), ', '.join(c.moved) or 'none', len(c.writes), sum(len(b) for _o, b in c.fresh) >> 10, n, c.free))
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
