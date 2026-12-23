"""card_back.py TARGET [--write]   TARGET = the mounted card like G:, the emulator's card image, or a bare ROOTFS.HFS (plan only).
Adds /usr/lib/leo-back.dylib (back-key\\out) to ios6\\ROOTFS.HFS in place, on top of whatever is installed there.
Without --write everything is planned and checked through an overlay only. Can be run again (a new
build replaces the old one if it fits its blocks). Writes go through rootfs_patch.open_target (HD2_UNDO).
--remove takes the file out again. --file PATH installs another file under that name (emulator tests only).
It does nothing until the kernel runs with leo_back_key=1."""
import os
import struct
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path[:0] = [W + r'\wifi-panel\tools', W + r'\bt-rootfs\tools']
import hfs  # noqa: E402
import rootfs_patch as rp  # noqa: E402
from bt_enable_daemons import Node  # noqa: E402

FOLDER, NAME, MODEL = '/usr/lib', 'leo-back.dylib', 'dyld'
new_file = open(W + r'\back-key\out\leo-back.dylib', 'rb').read()

remove = '--remove' in sys.argv
if '--file' in sys.argv:
    new_file = open(sys.argv[sys.argv.index('--file') + 1], 'rb').read()
disk, write = sys.argv[1].rstrip('\\'), '--write' in sys.argv
assert len(disk) != 2 or '--file' not in sys.argv, 'test files never go to the phone card'
if len(disk) == 2:
    if not os.path.isfile(disk + r'\XNUNEW\zImage'):
        sys.exit('this is not the HD2 card')
    where = (disk + r'\ios6\ROOTFS.HFS', None)
elif disk.upper().endswith('.HFS'):
    assert not write, 'a bare image is only planned'
    where = (disk, None)
else:
    where = (disk, 'ios6/ROOTFS.HFS')
    assert not (write and rp.qemu_running()), 'quit the emulator first'

f, total = rp.open_target(*where, False)
v = hfs.Volume(f)
assert v.sig == b'HX' and v.journal() == (False, True)
bs, writes, records = v.bs, [], dict(v.records())
folder = v.lookup(FOLDER)
there = (folder['cnid'], NAME) in records


def rd(at, n):
    f.seek(at)
    return f.read(n)


def u16(name):
    return tuple(ord(c) for c in name)


if there and not remove:
    rec = v.lookup(FOLDER + '/' + NAME)
    fork = v.data_fork(rec)
    if fork.read() != new_file:
        assert len(new_file) <= fork.blocks * bs, 'the new build needs more blocks'
        data, at = new_file.ljust(fork.blocks * bs, b'\0'), 0
        for start, n in fork.extents:
            writes.append((start * bs, data[at:at + n * bs]))
            at += n * bs
        writes.append((v.catalog_image_offset(rec['catalog_pos'] + 88), struct.pack('>Q', len(new_file))))
elif remove and not there:
    sys.exit('not installed, nothing to remove')
else:
    need, vh, old_bits = -(-len(new_file) // bs), bytearray(v.header), v.alloc.read()
    bits, run, start = bytearray(old_bits), 0, None
    if remove:
        gone = v.lookup(FOLDER + '/' + NAME)
        need, start = 0, 0
        for s0, n0 in v.data_fork(gone).extents:
            need += n0
            for b in range(s0, s0 + n0):
                bits[b >> 3] &= 255 ^ (0x80 >> (b & 7))
    for b in range(0 if remove else v.total_blocks):
        run = 0 if bits[b >> 3] >> (7 - (b & 7)) & 1 else run + 1
        if run == need:
            start = b - need + 1
            break
    assert start is not None, 'no free run'
    for b in range(start, start + (0 if remove else need)):
        bits[b >> 3] |= 0x80 >> (b & 7)

    hdr = bytearray(v.catalog.read(0, 512))
    size, node_no = struct.unpack_from('>H', hdr, 32)[0], struct.unpack_from('>I', hdr, 24)[0]
    leaves = []
    while node_no:
        raw = v.catalog.read(node_no * size, size)
        assert raw[8] == 0xFF
        leaves.append(Node(node_no, raw, size))
        node_no = struct.unpack_from('>I', raw, 0)[0]
    first = {x.number: x.key(0) for x in leaves}

    def insert(key, record):
        leaf = [x for x in leaves if x.key(0) < key][-1]
        keys = [leaf.key(i) for i in range(leaf.count)]
        at = sum(1 for k in keys if k < key)
        assert at and key not in keys and leaf.free() >= len(record) + 2, ('no room in leaf', leaf.number, leaf.free())
        recs = [leaf.record(i) for i in range(leaf.count)]
        leaf.rebuild(recs[:at] + [record] + recs[at:])

    def take_out(key):
        leaf = [x for x in leaves if x.key(0) <= key][-1]
        i = [leaf.key(k) for k in range(leaf.count)].index(key)
        assert i, 'first record of a leaf'
        recs = [leaf.record(k) for k in range(leaf.count)]
        leaf.rebuild(recs[:i] + recs[i + 1:])

    # an unused catalog ID that sorts into the leaf with the most room (nodes are never split here)
    used_ids = {k[0] for x in leaves for k in (x.key(i) for i in range(x.count))} | {r['cnid'] for r in records.values()}
    top, best = struct.unpack_from('>I', vh, 64)[0], None
    for x in leaves:
        if best and x.free() <= best[0]:
            continue
        ids = [c for c in range(max(x.key(0)[0] + 1, 16), min(x.key(x.count - 1)[0], top)) if c not in used_ids]
        if ids:
            best = (x.free(), ids[0])
    assert best and best[0] > 400, 'no unused catalog ID beside a leaf with room'
    cnid = best[1]

    # the record head comes from dyld, a plain root:wheel 755 file in the same folder
    head = bytearray(v.lookup(FOLDER + '/' + MODEL)['raw'][:88])
    assert struct.unpack_from('>H', head, 0)[0] == 2 and struct.unpack_from('>II', head, 32) == (0, 0)
    assert struct.unpack_from('>H', head, 42)[0] == 0o100755 and head[40:42] == b'\0\0', 'dyld is not a plain 755 file'
    struct.pack_into('>I', head, 8, cnid)
    n, units = len(NAME), NAME.encode('utf-16-be')
    forks = struct.pack('>QIIII', len(new_file), 0, need, start, need).ljust(80, b'\0') + bytes(80)
    if remove:
        take_out((folder['cnid'], u16(NAME)))
        take_out((gone['cnid'], ()))
    else:
        insert((folder['cnid'], u16(NAME)), struct.pack('>HIH', 6 + 2 * n, folder['cnid'], n) + units + bytes(head) + forks)
        insert((cnid, ()), struct.pack('>HIH', 6, cnid, 0) + struct.pack('>HHIH', 4, 0, folder['cnid'], n) + units)
    step = -1 if remove else 1
    fkey = (folder['parent'], u16(folder['name']))
    leaf = [x for x in leaves if x.key(0) <= fkey][-1]
    o = leaf.offsets()[[leaf.key(k) for k in range(leaf.count)].index(fkey)]
    p = o + 2 + struct.unpack_from('>H', leaf.raw, o)[0]
    kind, _fl, valence, fid = struct.unpack_from('>HHII', leaf.raw, p)
    assert kind == 1 and fid == folder['cnid']
    struct.pack_into('>I', leaf.raw, p + 4, valence + step)
    struct.pack_into('>I', hdr, 20, struct.unpack_from('>I', hdr, 20)[0] + 2 * step)
    struct.pack_into('>I', vh, 32, struct.unpack_from('>I', vh, 32)[0] + step)
    struct.pack_into('>I', vh, 48, v.free_blocks - step * need)

    if not remove:
        writes.append((start * bs, new_file.ljust(need * bs, b'\0')))
    pos = 0
    for a, cnt in v.alloc.extents:
        for k in range(pos, pos + cnt * bs, 512):
            if old_bits[k:k + 512] != bytes(bits[k:k + 512]):
                writes.append((a * bs + k - pos, bytes(bits[k:k + 512])))
        pos += cnt * bs
    for x in leaves:
        assert x.key(0) == first[x.number]
        if bytes(x.raw) != v.catalog.read(x.number * size, size):
            writes.append((v.catalog_image_offset(x.number * size), bytes(x.raw)))
    writes.append((v.catalog_image_offset(0), bytes(hdr)))
    writes.append((1024, bytes(vh)))
    alt = v.total_blocks * bs - 1024
    if rd(alt, 2) == v.sig:
        writes.append((alt, bytes(vh)))
    print('removing', NAME) if remove else print('%s: %d bytes, %d blocks at %d, CNID %d (leaf with %d bytes free)' % (NAME, len(new_file), need, start, cnid, best[0]))


def gap(vol):
    m = vol.alloc.read()
    free = sum(bin(x ^ 255).count('1') for x in m[:vol.total_blocks >> 3])
    free += sum(1 for q in range(vol.total_blocks & ~7, vol.total_blocks) if not m[q >> 3] >> (7 - (q & 7)) & 1)
    return free - vol.free_blocks


stock_gap = gap(v)


def check(vol):
    assert remove or vol.read_file(FOLDER + '/' + NAME) == new_file
    here = vol.records()
    assert len(here) == len(records) + (-1 if remove else 0 if there else 1)
    for k, r in records.items():
        if remove and k == (folder['cnid'], NAME):
            assert k not in here
            continue                # nothing else changed (the folder's own count aside)
        assert here[k]['raw'] == r['raw'] or r['cnid'] == folder['cnid'] or (there and k == (folder['cnid'], NAME)), k
    assert struct.unpack_from('>I', vol.lookup(FOLDER)['raw'], 4)[0] == len(list(vol.listdir(FOLDER)))
    last, n = None, 0
    for _pos, leaf, o in vol._leaves(vol.catalog):
        _kl, parent, ln = struct.unpack_from('>HIH', leaf, o)
        k = (parent, struct.unpack_from('>%dH' % ln, leaf, o + 8))
        assert last is None or last < k
        last, n = k, n + 1
    assert n == struct.unpack_from('>I', vol.catalog.read(0, 512), 20)[0] and gap(vol) == stock_gap


check(hfs.Volume(rp.Overlay(f, writes)))
print('PLAN OK,', len(writes), 'writes' + (' (already installed)' if not writes else ''))
if write and writes:
    f.close()
    f, _ = rp.open_target(*where, True)
    for at, new in writes:
        f.seek(at)
        f.write(new)
    f.flush()
    f.close()
    f, _ = rp.open_target(*where, False)
    for at, new in writes:
        assert rd(at, len(new)) == new, at
    check(hfs.Volume(f))
    print('WRITTEN AND READ BACK OK')
f.close()
