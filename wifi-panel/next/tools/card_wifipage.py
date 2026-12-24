"""card_wifipage.py TARGET [--write]   the Wi-Fi page of Settings with the network's own page behind the blue arrow.
TARGET = the mounted card like G:, the emulator's card image, or a bare ROOTFS.HFS.  Without --write: plan and check only.
Replaces two files in /System/Library/PreferenceBundles/HD2WiFiSettings.bundle: HD2WiFiSettings (gets new blocks when it needs them) and Info.plist.
Works with every kernel: 'Forget this Network' is there only with one that offers it, 'Renew Lease' only with a leo-wifi-dhcp that listens.
Can be run again. On a drive --write needs HD2_UNDO=FILE, a new file: the old bytes go there, tools\\undo.py puts them back.
Everything written is read back. HD2_PAGE=FOLDER: another built HD2WiFiSettings.bundle (the old page again, for instance)."""
import hashlib
import os
import plistlib
import struct
import sys

sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, W + r'\music')
from hfs_add import Changes, Refused, bitmap_free, rp, tree_check, units  # noqa: E402

BUNDLE = '/System/Library/PreferenceBundles/HD2WiFiSettings.bundle'
NEW = os.environ.get('HD2_PAGE') or W + r'\wifi-panel\next\out\panel-iokit\HD2WiFiSettings.bundle'
KEEP_FREE = 512


def stop(text):
    sys.exit('STOP: %s; nothing written' % text)


def put(c, path, data):
    """Changes.replace(), but a file that is too short for data gets more blocks behind the ones it has; returns how many"""
    rec = c.v.lookup(path)
    fork = c.v.data_fork(rec)
    if fork.read() == data:
        return 0
    more = max(0, -(-len(data) // c.bs) - fork.blocks)
    old = list(fork.extents)
    if c.free - more < KEEP_FREE:
        raise Refused('only %d free blocks would be left' % (c.free - more))
    new = c.take(more) if more else []
    if len(old) + len(new) > 8:
        raise Refused('%s would be in more than eight pieces' % path)
    whole, at = data.ljust((fork.blocks + more) * c.bs, b'\0'), 0
    for where, pieces in ((c.writes, old), (c.fresh, new)):
        for start, n in pieces:
            where.append((start * c.bs, whole[at:at + n * c.bs]))
            at += n * c.bs
    assert at == len(whole)
    if more:
        c.field(48, -more)
        c.added_blocks += more

    def fork_of(d):
        head = struct.unpack_from('>QII', d, 88)
        assert head[2] == fork.blocks
        table = b''.join(struct.pack('>II', *e) for e in old + new).ljust(64, b'\0')
        struct.pack_into('>QII', d, 88, len(data), head[1], fork.blocks + more)
        d[104:168] = table
    c.tree.change((rec['parent'], units(rec['name'])), fork_of)
    c.replaced[path] = data
    return more


def verify(c, v):
    """v is the old volume with other contents of c.replaced and nothing else"""
    n = tree_check(v)
    old, new = c.v.records(), v.records()
    changed = {(r['parent'], r['name']) for r in (c.look(p) for p in c.replaced)}
    assert set(new) == set(old)
    for k, r in old.items():
        assert k in changed or new[k]['raw'] == r['raw'], k
    for p, data in c.replaced.items():
        assert v.read_file(p) == data, p
        a, b = c.v.lookup(p)['raw'], v.lookup(p)['raw']
        assert a[:88] == b[:88] and a[168:] == b[168:], p
        blocks = [x for s, k in v.data_fork(v.lookup(p)).extents for x in range(s, s + k)]
        was = [x for s, k in c.v.data_fork(c.v.lookup(p)).extents for x in range(s, s + k)]
        assert blocks[:len(was)] == was and len(set(blocks)) == len(blocks)
        assert all(not c.old_bits[x >> 3] >> (7 - (x & 7)) & 1 for x in blocks[len(was):])
    assert v.free_blocks == c.v.free_blocks - c.added_blocks and bitmap_free(v) - v.free_blocks == bitmap_free(c.v) - c.v.free_blocks
    return n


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
        c = Changes(f)
        for name in ('HD2WiFiSettings', 'Info.plist'):
            with open(NEW + '\\' + name, 'rb') as g:
                data = g.read()
            there = c.v.read_file(BUNDLE + '/' + name)
            if name == 'Info.plist':
                assert plistlib.loads(there)['CFBundleIdentifier'] == plistlib.loads(data)['CFBundleIdentifier']
            more = put(c, BUNDLE + '/' + name, data)
            print('%s: %s %d bytes -> %s %d bytes, %d blocks more' % (name, hashlib.sha256(there).hexdigest()[:12], len(there),
                                                                     hashlib.sha256(data).hexdigest()[:12], len(data), more))
        c.finish()
    except Refused as e:
        stop(e)
    n = verify(c, c.plan())
    print('PLAN OK: %d writes (%d KB) and %d KB into free blocks; catalog checked, %d records; %d blocks stay free'
          % (len(c.writes), sum(len(b) for _o, b in c.writes) >> 10, sum(len(b) for _o, b in c.fresh) >> 10, n, c.free))
    if not c.writes and not c.fresh:
        print('already installed' + (', nothing written' if write else ''))
        return f.close()
    f.close()
    if not write:
        return
    g, _size = rp.open_target(*where, True)
    c.commit(g)
    g.close()
    f, _size = rp.open_target(*where, False)
    for at, new in c.fresh + c.writes:
        f.seek(at)
        assert f.read(len(new)) == new, 'READ BACK DIFFERS at %d' % at
    print('WRITTEN AND READ BACK OK; undo journal:', os.environ.get('HD2_UNDO', 'none (image file)'))
    f.close()


main()
