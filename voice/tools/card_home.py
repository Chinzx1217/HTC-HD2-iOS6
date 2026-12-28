"""card_home.py G:|ROOTFS.HFS|RAW-CARD.img [--kernel ZIMAGE] [--write] [--old]
usr\\lib\\leo-search.dylib -> the one of voice\\out2: a short press of Home closes the Voice Control panel on the home screen too. On the card may
be the file of voice\\out (kernels B14g to B14v) or of winkey\\out2 (older). Without --write: check only.
--old      puts the file of voice\\out back (the undo journal puts back what was there, as long as it is good)
--kernel   also checks that this zImage takes exactly the file that is being installed
Kernel and file belong together (apply_home.py). One without the other is safe: the kernel does not use a file it does not know, so there is no
Windows key, no smooth search page and no background of the Voice Control panel then, and nothing else changes.
On a drive --write needs HD2_UNDO=FILE, a new file: the old bytes go there, tools\\undo.py puts them back (before anything
else is written to the card). Everything written is read back. Never writes while HD2DATA.BIN is there.
Made from card_panel.py."""
import hashlib
import os
import sys

sys.dont_write_bytecode = True
K = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.path.dirname(K)
sys.path[:0] = [W + r'\hd2-settings\next\tools', W + r'\music']
from grow import Grow, check  # noqa: E402
from hfs_add import Refused, rp  # noqa: E402

FILE = '/usr/lib/leo-search.dylib'
NEW, OLD, OLDER = K + r'\out2\leo-search.dylib', K + r'\out\leo-search.dylib', W + r'\winkey\out2\leo-search.dylib'
SHA = {NEW: 'ec164c2fb3ccf7897bdb1ff9e5b298626f4206ee48d792b740dab737308bf392',
       OLD: '72cc8ffb78a7d15b10bd0f278f890c2f621e1bd2825beb596a17a0f63be87584',
       OLDER: '8715beefe17c9d086dc861e4552e6939f1d6de09f091ca38cf53a13e3d4eb95a'}
KEEP_FREE = 512


def stop(text):
    sys.exit('STOP: %s; nothing written' % text)


def read(path):
    with open(path, 'rb') as f:
        return f.read()


def main():
    args = sys.argv[1:]
    kernel = None
    if '--kernel' in args:
        i = args.index('--kernel')
        kernel = (args[i + 1:i + 2] or [None])[0]
        del args[i:i + 2]
        if not kernel:
            sys.exit(__doc__)
    if not args or args[0].startswith('-') or set(args[1:]) - {'--write', '--old'}:
        sys.exit(__doc__)
    disk, write, want = args[0].rstrip('\\'), '--write' in args, OLD if '--old' in args else NEW
    ours = {p: read(p) for p in (NEW, OLD, OLDER)}
    for p, data in ours.items():
        if hashlib.sha256(data).hexdigest() != SHA[p]:
            stop(p + ' is not the tested file')
    if kernel and hashlib.sha256(ours[want]).digest() not in read(kernel):
        stop('this kernel does not know this leo-search.dylib')
    if kernel:
        print('this kernel takes this leo-search.dylib')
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
            stop('leo-search.dylib on this card is one I do not know (%s)' % hashlib.sha256(there).hexdigest()[:16])
        print('on the card: ' + {NEW: 'Voice Control panel, Home closes it everywhere', OLD: 'Voice Control panel (voice out)', OLDER: 'Windows key and Home switch (winkey out2)'}[known[0]])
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
