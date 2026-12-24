"""card_back_keyboard.py TARGET [--write] [--old]   /usr/lib/leo-back.dylib that also closes the keyboard (back-keyboard\\out).
TARGET = the mounted card like G:, a bare ROOTFS.HFS, or a raw image of a whole card.  Without --write: plan and check only.
Exactly one file changes, owner and rights stay. No kernel belongs to it: it works with every kernel that has the back key.
Refused when the file on the card is neither the one with the key vibration (keyvib\\out), nor the first one, nor this one.
--old      puts the one with the key vibration back (when the undo file is no longer good)
On a drive --write needs HD2_UNDO=FILE, a new file: the old bytes go there, tools\\undo.py puts them back. Everything written is
read back. Never writes while HD2DATA.BIN is there."""
import hashlib
import os
import sys

sys.dont_write_bytecode = True
K = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.path.dirname(os.path.dirname(K))
sys.path[:0] = [W + r'\hd2-settings\next\tools', W + r'\music']
from grow import Grow, check  # noqa: E402
from hfs_add import Refused, rp  # noqa: E402

FILE = '/usr/lib/leo-back.dylib'
NEW, OLD, FIRST = K + r'\out\leo-back.dylib', W + r'\keyvib\out\leo-back.dylib', W + r'\back-key\out\leo-back-ECF70CF4.dylib'
SHA = {NEW: '4bf6f9fef6ffb749065926f8201c55f303154d43edb071c8259c2103d7d5d1e5', OLD: '08f9d88891cc997c3ff5c8dccda8d1814389af0a958269806dab0df1d376b2df',
       FIRST: 'ecf70cf4b31c484d4d622810a9ad5c0e340fd2cffdb061453463f6bce4a42af4'}
KEEP_FREE = 512


def stop(text):
    sys.exit('STOP: %s; nothing written' % text)


def read(path):
    with open(path, 'rb') as f:
        return f.read()


def main():
    args = sys.argv[1:]
    if not args or args[0].startswith('-') or set(args[1:]) - {'--write', '--old'}:
        sys.exit(__doc__)
    disk, write, want = args[0].rstrip('\\'), '--write' in args, OLD if '--old' in args else NEW
    ours = {p: read(p) for p in (NEW, OLD, FIRST)}
    for p, data in ours.items():
        if hashlib.sha256(data).hexdigest() != SHA[p]:
            stop(p + ' is not the tested file')
    if len(disk) == 2:
        if not os.path.isfile(disk + r'\XNUNEW\zImage'):
            stop('this is not the HD2 card')
        where = disk + r'\ios6\ROOTFS.HFS', None
        if write and (not os.environ.get('HD2_UNDO') or os.path.exists(os.environ['HD2_UNDO'])):
            stop('--write needs HD2_UNDO=FILE, a file that does not exist yet')
    else:
        where = disk, None if disk.upper().endswith('.HFS') else 'ios6/ROOTFS.HFS'
        if write and '\\RUN55\\' in os.path.abspath(disk).upper():
            stop('RUN55 is read-only')
        if write and where[1] and rp.qemu_running():
            stop('a qemu-system process is running: not touching a card image')
        if write and os.environ.get('HD2_UNDO') and os.path.exists(os.environ['HD2_UNDO']):
            stop('HD2_UNDO exists already')
    f, _size = rp.open_target(*where, False)
    try:
        c = Grow(f)
        there = c.v.read_file(FILE)
        known = [p for p in ours if ours[p] == there]
        if not known:
            stop('leo-back.dylib on this card is one I do not know (%s)' % hashlib.sha256(there).hexdigest()[:16])
        print('on the card: ' + {NEW: 'back key that closes the keyboard', OLD: 'back key and key vibration', FIRST: 'back key only'}[known[0]])
        if known[0] == want:
            print('already installed' + (', nothing written' if write else ''))
            return
        c.put(FILE, ours[want])
        if c.free < KEEP_FREE:
            stop('only %d free blocks would be left' % c.free)
        c.finish()
        n = check(c, c.plan())
        assert c.plan().read_file(FILE) == ours[want]
    except (Refused, FileNotFoundError) as e:
        stop(e)
    finally:
        f.close()
    print('PLAN OK: %d writes and %d KB into free blocks; catalog checked, %d records; %d blocks stay free'
          % (len(c.writes), sum(len(b) for _o, b in c.fresh) >> 10, n, c.free))
    if not write:
        return
    g, _size = rp.open_target(*where, True)
    c.commit(g)
    g.close()
    f, _size = rp.open_target(*where, False)
    for at, new in c.fresh + c.writes:
        f.seek(at)
        assert f.read(len(new)) == new, 'READ BACK DIFFERS at %d' % at
    f.close()
    print('WRITTEN AND READ BACK OK; undo journal:', os.environ.get('HD2_UNDO', 'none'))


main()
