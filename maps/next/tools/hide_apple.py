"""hide_apple.py TARGET [--write] [--show]     TARGET as for card_app.py
Hides the icon of Apple's Maps, which cannot work on this phone (NOTES.txt), or shows it again with --show: the tag "hidden" in its Info.plist, as Apple's own
hidden apps have it. Nothing else of Maps.app is changed and nothing is deleted. A step of its own: HD2_UNDO=FILE keeps the old bytes, tools\\undo.py puts them back.
Only with our map app on the card. Can be run again. Without --write: a plan only."""
import os
import plistlib
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path[:0] = [W + r'\wifi-panel\tools', W + r'\music']
import hfs  # noqa: E402
import rootfs_patch as rp  # noqa: E402
from hfs_add import Changes, Refused, tree_check  # noqa: E402
from hfs_add import check as check_changes  # noqa: E402

INFO = '/Applications/Maps.app/Info.plist'


def stop(text):
    sys.exit('STOP: %s; nothing written' % text)


if len(sys.argv) < 2 or set(sys.argv[2:]) - {'--write', '--show'}:
    sys.exit(__doc__)
disk, write, show = sys.argv[1].rstrip('\\'), '--write' in sys.argv, '--show' in sys.argv
if len(disk) == 2:
    if not os.path.isfile(disk + r'\XNUNEW\zImage'):
        stop('this is not the HD2 card')
    where = (disk + r'\ios6\ROOTFS.HFS', None)
elif disk.upper().endswith('.HFS'):
    where = (disk, None)
else:
    where = (disk, 'ios6/ROOTFS.HFS')
    if write and rp.qemu_running():
        stop('quit the emulator first')
f, _ = rp.open_target(*where, False)
v = hfs.Volume(f)
if v.sig != b'HX' or v.journal() != (False, True):
    stop('not the expected kind of volume')
old = v.read_file(INFO)
info = plistlib.loads(old)
if info['CFBundleIdentifier'] != 'com.apple.Maps':
    stop('this is not Apple\'s Maps')
if not show:
    try:
        v.lookup('/Applications/HD2Maps.app/HD2Maps')
    except (KeyError, FileNotFoundError):
        stop('our map app is not on the card')
tags = [x for x in info.get('SBAppTags', []) if x != 'hidden'] + ([] if show else ['hidden'])
if tags == info.get('SBAppTags', []):
    print('PLAN OK, already so')
    sys.exit()
info['SBAppTags'] = tags
if not tags:
    del info['SBAppTags']
new = plistlib.dumps(info, fmt=plistlib.FMT_BINARY)
before = dict(v.records())
c = Changes(f)
try:
    c.replace(INFO, new)
    c.finish()
except Refused as e:
    stop(e)


def check(vol):
    tree_check(vol)
    assert vol.read_file(INFO) == new
    now, me = vol.records(), vol.lookup(INFO)
    assert set(now) == set(before) and all(r['raw'] == now[k]['raw'] for k, r in before.items() if k != (me['parent'], me['name']))


plan = c.plan()
check_changes(c, plan)
check(plan)
writes = c.fresh + c.writes
print('PLAN OK, Apple\'s Maps %s: %d -> %d bytes, %d writes' % ('shown' if show else 'hidden', len(old), len(new), len(writes)))
if write:
    f.close()
    f, _ = rp.open_target(*where, True)
    for at, b in writes:
        f.seek(at)
        f.write(b)
    f.flush()
    os.fsync(f.fileno())
    f.close()
    f, _ = rp.open_target(*where, False)
    check(hfs.Volume(f))
    print('WRITTEN AND READ BACK OK')
f.close()
