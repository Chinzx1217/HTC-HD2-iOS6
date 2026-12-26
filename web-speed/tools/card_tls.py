"""card_tls.py TARGET [--write]   /usr/lib/leo-tls.dylib of web-speed\\out on the card (web\\tools\\card_tls.py with this file). A kernel with boot argument leo_tls=1 or 2 uses it; every other kernel ignores it.
TARGET = the mounted card like G:, a bare ROOTFS.HFS, or a raw image / qcow2 mount of a whole card.  Without --write: plan and check only.
One new file (or new contents, if an older one of ours is there), root:wheel 644 like leo-back.dylib. On a drive --write needs HD2_UNDO=FILE, a new file:
the old bytes go there, tools\\undo.py puts them back. Everything written is read back. Never writes ROOTFS.HFS while HD2DATA.BIN
is there: then run it through the storage, cell\\calls\\card\\into_storage.py run THIS-FILE G: [--write]."""
import hashlib
import os
import sys

sys.dont_write_bytecode = True
B = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.path.dirname(B)
sys.path[:0] = [W + r'\hd2-settings\next\tools', W + r'\music']
from grow import Grow, check  # noqa: E402
from hfs_add import Refused, rp  # noqa: E402

SRC, FILE, MODEL = B + r'\out\leo-tls.dylib', '/usr/lib/leo-tls.dylib', '/usr/lib/leo-back.dylib'
KEEP_FREE = 512


def stop(text):
    sys.exit('STOP: %s; nothing written' % text)


def main():
    args = sys.argv[1:]
    if not args or args[0].startswith('-') or set(args[1:]) - {'--write'}:
        sys.exit(__doc__)
    disk, write, path = args[0].rstrip('\\'), '--write' in args, FILE
    with open(SRC, 'rb') as f:
        data = f.read()
    if data[:4] != b'\xce\xfa\xed\xfe':
        stop('leo-tls.dylib is not built')
    print('leo-tls.dylib', len(data), 'bytes', hashlib.sha256(data).hexdigest()[:16])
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
        if write and os.environ.get('HD2_UNDO') and os.path.exists(os.environ['HD2_UNDO']):
            stop('HD2_UNDO exists already')
    f, _size = rp.open_target(*where, False)
    try:
        c = Grow(f)
        p = c.v.perms(c.v.lookup(MODEL))
        try:
            there = c.v.read_file(path)
        except (KeyError, FileNotFoundError):
            there = None
        if there == data:
            print('already installed' + (', nothing written' if write else ''))
            return
        if there is None:
            c.file(path, data, p['uid'], p['gid'], p['mode'] & 0o7777)
        else:
            if b'leo-tls' not in there:
                stop('another leo-tls.dylib is on the card')
            c.put(path, data)
        c.finish()
        n = check(c, c.plan())
        assert c.plan().read_file(path) == data
        if c.plan().free_blocks < KEEP_FREE:
            stop('only %d free blocks would be left' % c.plan().free_blocks)
    except Refused as e:
        stop(e)
    finally:
        f.close()
    print('PLAN OK: %s; %d writes and %d KB into free blocks; catalog checked, %d records'
          % ('new file' if there is None else 'new contents', len(c.writes), sum(len(b) for _o, b in c.fresh) >> 10, n))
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
