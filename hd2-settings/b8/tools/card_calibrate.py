"""card_calibrate.py TARGET [--write]   B7's settings page with the compass calibration, on a card that has B7's page and daemon already.
TARGET = the mounted card like G:, the emulator's card image, or a bare ROOTFS.HFS.  Without --write: plan and check only.
Changes only files of /System/Library/PreferenceBundles/HD2Settings.bundle: the program (moves to new blocks, grow.py) and the texts.
Refused when leo-wifi-dhcp on the card is not B7's (next\\out\\daemon) or the same with "Renew Lease" (b8\\out\\daemon). No new kernel is needed; without B7's kernel the row is not shown.
On a drive --write needs HD2_UNDO=FILE, a new file: the old bytes go there, tools\\undo.py puts them back (before anything
else is written to the card). Everything written is read back. Never writes while HD2DATA.BIN is there."""
import hashlib
import os
import plistlib
import sys

sys.dont_write_bytecode = True
B8 = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
N = os.path.dirname(B8) + r'\next'
W = os.path.dirname(os.path.dirname(N))
sys.path[:0] = [N + r'\tools', W + r'\music']
from grow import Grow as Changes, check  # noqa: E402
from hfs_add import Refused, hfs, rp  # noqa: E402

OUT = B8 + r'\out'
BUNDLES, APP, DAEMON = '/System/Library/PreferenceBundles', '/Applications/Preferences.app', '/usr/local/libexec/leo-wifi-dhcp'
BUNDLE, LIST, ICON = BUNDLES + '/HD2Settings.bundle', APP + '/Settings.plist', APP + '/HD2Settings.png'
ROW = {'cell': 'PSLinkCell', 'bundle': 'HD2Settings', 'label': 'HTC HD2', 'id': 'HTC_HD2', 'icon': 'HD2Settings.png', 'isController': True}
KEEP_FREE = 512


def stop(text):
    sys.exit('STOP: %s; nothing written' % text)


def read(path):
    with open(path, 'rb') as f:
        return f.read()


def sha(data):
    return hashlib.sha256(data).hexdigest()


def main():
    if len(sys.argv) < 2 or set(sys.argv[2:]) - {'--write'}:
        sys.exit(__doc__)
    disk, write = sys.argv[1].rstrip('\\'), '--write' in sys.argv
    if len(disk) == 2:
        if not os.path.isfile(disk + r'\XNUNEW\zImage'):
            stop('this is not the HD2 card')
        where = (disk + r'\ios6\ROOTFS.HFS', None)
        if write and (not os.environ.get('HD2_UNDO') or 'HD2_REHEARSED' not in os.environ and os.path.exists(os.environ['HD2_UNDO'])):
            stop('--write needs HD2_UNDO=FILE, a file that does not exist yet')
    elif disk.upper().endswith('.HFS'):
        where = (disk, None)
        if write and '\\RUN55\\' in os.path.abspath(disk).upper():
            stop('RUN55 is read-only')
    else:
        where = (disk, 'ios6/ROOTFS.HFS')
        if write and rp.qemu_running():
            stop('quit the emulator first')
    f, _size = rp.open_target(*where, False)
    try:
        c = plan(f)
    except Refused as e:
        stop(e)
    n = check(c, c.plan())
    result = c.plan()
    rows = [x.get('label') for x in plistlib.loads(result.read_file(LIST))['items']]
    assert rows.count('HTC HD2') == 1 and result.read_file(BUNDLE + '/HD2Settings') == read(OUT + r'\panel\HD2Settings.bundle\HD2Settings')
    print('moved to new blocks:', ', '.join(c.moved) or 'nothing')
    print('PLAN OK: %d new entries, %d writes (%d KB) and %d KB into free blocks; catalog checked, %d records; %d blocks stay free'
          % (len(c.made), len(c.writes), sum(len(b) for _o, b in c.writes) >> 10, sum(len(b) for _o, b in c.fresh) >> 10, n, c.free))
    if not c.writes and not c.fresh:
        print('already installed' + (', nothing written' if write else ''))
        return f.close()
    if not write:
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


def plan(f):
    c = Changes(f)
    v = c.v
    if v.read_file(DAEMON) not in [read(x + r'\out\daemon\leo-wifi-dhcp') for x in (N, B8)] or not c.look(BUNDLE):
        raise Refused("B7's page and daemon are not on this card: card_b7.py first")

    def attributes(path):
        p = v.perms(v.lookup(path))
        return p['uid'], p['gid'], p['mode'] & 0o7777
    folder, program, plain = (attributes(BUNDLES + '/HD2WiFiSettings.bundle' + x) for x in ('', '/HD2WiFiSettings', '/Info.plist'))
    top = OUT + r'\panel\HD2Settings.bundle'
    names = sorted(os.path.relpath(os.path.join(d, n), top).replace('\\', '/') for d, _s, files in os.walk(top) for n in files)
    assert names == sorted(['HD2Settings', 'Info.plist'] + [x + '.lproj/HD2Settings.strings' for x in ('English', 'Japanese', 'zh_CN', 'zh_TW')]), names
    old = c.look(BUNDLE)
    if old:
        try:
            mine = plistlib.loads(v.read_file(BUNDLE + '/Info.plist'))['CFBundleIdentifier'] == 'org.htcleo.preferences.hd2'
        except (KeyError, FileNotFoundError):
            mine = False
        if not mine:
            raise Refused('another HD2Settings.bundle is on this card')
    c.folder(BUNDLE, *folder)
    for x in names:
        if '/' in x:
            c.folder(BUNDLE + '/' + x.split('/')[0], *folder)
    for x in names:
        path, data = BUNDLE + '/' + x, read(top + '\\' + x.replace('/', '\\'))
        if c.look(path):
            c.put(path, data)
        else:
            c.file(path, data, *(program if x == 'HD2Settings' else plain))
    icon = read(OUT + r'\panel\HD2Settings.png')
    if c.look(ICON):
        c.replace(ICON, icon)
    else:
        c.file(ICON, icon, *attributes(APP + '/Bluetooth.png'))
    # the row
    whole = plistlib.loads(v.read_file(LIST))
    items = whole['items']
    have = [i for i, x in enumerate(items) if x.get('id') == ROW['id']]
    if have:
        assert len(have) == 1
        items[have[0]] = dict(ROW)
        if whole != plistlib.loads(v.read_file(LIST)):
            c.replace(LIST, plistlib.dumps(whole, fmt=plistlib.FMT_BINARY))
    else:
        at = [i for i, x in enumerate(items) if x.get('label') == 'Privacy']
        if len(at) != 1 or items[at[0] + 1].get('cell') != 'PSGroupCell':
            raise Refused('the list of Settings is another one than expected')
        items.insert(at[0] + 1, dict(ROW))
        c.replace(LIST, plistlib.dumps(whole, fmt=plistlib.FMT_BINARY))
    print('row "HTC HD2":', 'already there' if have else 'new, after Privacy')
    if c.free < KEEP_FREE:
        raise Refused('only %d free blocks would be left' % c.free)
    c.finish()
    return c


main()
