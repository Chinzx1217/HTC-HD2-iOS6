"""card_winkey.py TARGET [--write] [--old] [--kernel zImage]   /usr/lib/leo-search.dylib with the Windows key, on a card that has B8's files.
TARGET = the mounted card like G:, or a bare ROOTFS.HFS.  Without --write: plan and check only.
Exactly one file changes; it outgrows its place and moves to new blocks (hd2-settings\\next\\tools\\grow.py), its owner and rights stay.
Refused when the file on the card is neither search-smooth's (on the phone since B6) nor this one.
--old      puts search-smooth's file back, for a kernel without the Windows key (when the undo file is no longer good)
--kernel   also checks that this zImage takes exactly the file that is being installed
Kernel and file belong together. One without the other is safe: the kernel does not use a file it does not know, so there is no
Windows key and no smooth search page then, and nothing else changes.
On a drive --write needs HD2_UNDO=FILE, a new file: the old bytes go there, tools\\undo.py puts them back (before anything
else is written to the card). Everything written is read back. Never writes while HD2DATA.BIN is there."""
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
NEW, OLD = K + r'\out\leo-search.dylib', W + r'\search-smooth\out\leo-search.dylib'
SHA = {NEW: 'f89279c4d3ec2cba5bb3081846db6ad0aa82daa83f1a6fd4d680511277b1109f', OLD: '46bfd1e2e8e71bb04af3b3385b670d6b3e78f1320be7efab9a37b6f262161fea'}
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
    ours = {p: read(p) for p in (NEW, OLD)}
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
        where = disk + r'\ios6\ROOTFS.HFS'
        if write and (not os.environ.get('HD2_UNDO') or os.path.exists(os.environ['HD2_UNDO'])):
            stop('--write needs HD2_UNDO=FILE, a file that does not exist yet')
    else:
        where = disk
        if not where.upper().endswith('.HFS'):
            sys.exit(__doc__)
        if write and '\\RUN55\\' in os.path.abspath(where).upper():
            stop('RUN55 is read-only')
    f, _size = rp.open_target(where, None, False)
    try:
        c = Grow(f)
        there = c.v.read_file(FILE)
        known = [p for p in ours if ours[p] == there]
        if not known:
            stop('leo-search.dylib on this card is one I do not know (%s)' % hashlib.sha256(there).hexdigest()[:16])
        print('on the card: the file %s the Windows key' % ('with' if known[0] == NEW else 'without'))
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
    g, _size = rp.open_target(where, None, True)
    c.commit(g)
    g.close()
    f, _size = rp.open_target(where, None, False)
    for at, new in c.fresh + c.writes:
        f.seek(at)
        assert f.read(len(new)) == new, 'READ BACK DIFFERS at %d' % at
    f.close()
    print('WRITTEN AND READ BACK OK; undo journal:', os.environ.get('HD2_UNDO', 'none'))


main()
