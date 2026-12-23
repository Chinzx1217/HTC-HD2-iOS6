"""card_bt.py TARGET [--off] [--write]   TARGET = the mounted card like G:, a card image, or a bare ROOTFS.HFS (plan only).
Changes ios6\\ROOTFS.HFS in place, everything Apple's Bluetooth daemons need:
  1. /private/etc/bluetool/ with the HD2 boot script and firmware (new folder, two new files);
  2. the one-byte start-up fix of /usr/sbin/BTServer (see btserver_fix.py);
  3. com.apple.BlueTool.plist and com.apple.BTServer.plist move from LaunchDaemons.disabled to LaunchDaemons.
--off moves the two plists back and changes nothing else. Without --write everything is
planned and checked through an overlay only. Can be run again. Use together with leo_bt=1."""
import os
import struct
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path[:0] = [W + r'\wifi-panel\tools', W + r'\bt-rootfs\tools']
import hfs  # noqa: E402
import rootfs_patch as rp  # noqa: E402
from bt_enable_daemons import DST, SRC, Node  # noqa: E402

PLISTS = ['com.apple.BlueTool.plist', 'com.apple.BTServer.plist']
ETC, FOLDER = '/private/etc', 'bluetool'
FILES = {n: open(W + r'\bt-rootfs\private\etc\bluetool\%s' % n, 'rb').read() for n in ('BCM4329B1.boot.script', 'bcm4329.hcd')}
SERVER = '/usr/sbin/BTServer'

disk, write, off = sys.argv[1].rstrip('\\'), '--write' in sys.argv, '--off' in sys.argv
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
bs, writes, before = v.bs, [], dict(v.records())


def rd(at, n):
    f.seek(at)
    return f.read(n)


def u16(name):
    return tuple(struct.unpack('>%dH' % len(name), name.encode('utf-16-be')))


def rec_key(folder):
    return folder['parent'], u16(folder['name'])


# ---- the catalog as a list of leaves ----
hdr = bytearray(v.catalog.read(0, 512))
size, node_no = struct.unpack_from('>H', hdr, 32)[0], struct.unpack_from('>I', hdr, 24)[0]
leaves, stock = [], {}
while node_no:
    raw = v.catalog.read(node_no * size, size)
    assert raw[8] == 0xFF
    leaves.append(Node(node_no, raw, size))
    stock[node_no] = raw
    node_no = struct.unpack_from('>I', raw, 0)[0]
added = 0


def find(key):
    leaf = [x for x in leaves if x.key(0) <= key][-1]
    return leaf, [leaf.key(i) for i in range(leaf.count)].index(key)


def insert(key, record):
    global added
    leaf = [x for x in leaves if x.key(0) < key][-1]
    keys = [leaf.key(i) for i in range(leaf.count)]
    at = sum(1 for k in keys if k < key)
    assert at and key not in keys and leaf.free() >= len(record) + 2, ('no room in leaf', leaf.number, leaf.free())
    recs = [leaf.record(i) for i in range(leaf.count)]
    leaf.rebuild(recs[:at] + [record] + recs[at:])
    added += 1


def remove(key):
    global added
    leaf, i = find(key)
    assert i, 'first record of a leaf: the index would change'
    recs = [leaf.record(k) for k in range(leaf.count)]
    leaf.rebuild(recs[:i] + recs[i + 1:])
    added -= 1
    return recs[i]


def body(key):
    """(leaf, offset of the record data)"""
    leaf, i = find(key)
    o = leaf.offsets()[i]
    return leaf, o + 2 + struct.unpack_from('>H', leaf.raw, o)[0]


def count(folder, items, folders=0):
    leaf, p = body(rec_key(folder))
    kind, flags, valence, cnid = struct.unpack_from('>HHII', leaf.raw, p)
    assert kind == 1 and cnid == folder['cnid'] and valence + items >= 0
    struct.pack_into('>I', leaf.raw, p + 4, valence + items)
    if flags & 0x10:                        # HFSX folder count of sub-folders
        struct.pack_into('>I', leaf.raw, p + 84, struct.unpack_from('>I', leaf.raw, p + 84)[0] + folders)


vh = bytearray(v.header)
alloc_old = v.alloc.read()
bits = bytearray(alloc_old)
used = 0


def take(blocks):
    global used
    run = 0
    for b in range(v.total_blocks):
        run = 0 if bits[b >> 3] >> (7 - (b & 7)) & 1 else run + 1
        if run == blocks:
            for k in range(b - blocks + 1, b + 1):
                bits[k >> 3] |= 0x80 >> (k & 7)
            used += blocks
            return b - blocks + 1
    sys.exit('no free run of %d blocks' % blocks)


def template(folder, kind):
    """An 88-byte record head of the same kind from the same folder, made root:wheel 755 / 644."""
    for r in v.records().values():
        if r['parent'] == folder['cnid'] and struct.unpack_from('>H', r['raw'], 0)[0] == kind:
            head = bytearray(r['raw'][:88])
            if struct.unpack_from('>H', head, 42)[0] >> 12 != (4 if kind == 1 else 8):
                continue                    # a symbolic link
            flags = struct.unpack_from('>H', head, 2)[0] & (0x10 if kind == 1 else 0x02)
            struct.pack_into('>H', head, 2, flags)
            struct.pack_into('>IIBBHI', head, 32, 0, 0, 0, 0, 0o040755 if kind == 1 else 0o100644, 0 if kind == 1 else 1)
            head[48:80] = bytes(32)         # Finder information
            struct.pack_into('>I', head, 80, 0)
            struct.pack_into('>I', head, 84, 0)
            return head
    sys.exit('no template')


def make(parent_cnid, name, cnid, head, tail):
    units, n = name.encode('utf-16-be'), len(name)
    struct.pack_into('>I', head, 8, cnid)
    insert((parent_cnid, u16(name)), struct.pack('>HIH', 6 + 2 * n, parent_cnid, n) + units + bytes(head) + tail)
    insert((cnid, ()), struct.pack('>HIH', 6, cnid, 0) + struct.pack('>HHIH', 4 if tail else 3, 0, parent_cnid, n) + units)


def spare_ids(n):
    """n consecutive unused catalog IDs that sort into the middle of a leaf with room for all new
    records. The last leaf (where the next new IDs would go) is full, and this tool never splits a node."""
    top = struct.unpack_from('>I', vh, 64)[0]
    keys = {k[0] for x in leaves for k in (x.key(i) for i in range(x.count))} | {r['cnid'] for r in before.values()}
    best = None
    for x in leaves:
        room = x.free()
        low, high = x.key(0)[0] + 1, x.key(x.count - 1)[0]
        if room < 1000 or (best and room <= best[0]):
            continue
        for c in range(max(low, 16), min(high, top - n)):
            if not any(c + k in keys for k in range(n)):
                best = (room, list(range(c, c + n)))
                break
    if not best:
        sys.exit('no unused catalog IDs beside a leaf with room')
    print('catalog IDs', best[1], 'in a leaf with %d bytes free' % best[0])
    return best[1]


# 1. script and firmware
etc = v.lookup(ETC)
if off:
    pass
elif (etc['cnid'], FOLDER) in before:
    for n, data in FILES.items():
        assert v.read_file('%s/%s/%s' % (ETC, FOLDER, n)) == data, 'another %s is there' % n
    print('bluetool folder is already there')
else:
    ids = spare_ids(1 + len(FILES))
    home, head = ids[0], template(etc, 1)
    struct.pack_into('>I', head, 4, len(FILES))
    file_head = bytes(template(etc, 2))
    make(etc['cnid'], FOLDER, home, head, b'')
    count(etc, 1, 1)
    for cnid, (n, data) in zip(ids[1:], FILES.items()):
        blocks = -(-len(data) // bs)
        start = take(blocks)
        make(home, n, cnid, bytearray(file_head), struct.pack('>QIIII', len(data), 0, blocks, start, blocks).ljust(80, b'\0') + bytes(80))
        writes.append((start * bs, data.ljust(blocks * bs, b'\0')))
        print('%s: %d bytes, %d blocks at %d, CNID %d' % (n, len(data), blocks, start, cnid))
    struct.pack_into('>I', vh, 32, struct.unpack_from('>I', vh, 32)[0] + len(FILES))
    struct.pack_into('>I', vh, 36, struct.unpack_from('>I', vh, 36)[0] + 1)
    struct.pack_into('>I', vh, 48, v.free_blocks - used)

# 2. BTServer
fixed = open(W + r'\bt-rootfs\out\btserver-fix\stage\BTServer', 'rb').read()
server = v.read_file(SERVER)
if not off and server != fixed:
    changes = rp.runs(0, server, fixed)
    assert len(server) == len(fixed) and sum(len(n) for _o, _a, n in changes) < 100, 'this is not the stock BTServer'
    fork, pos = v.data_fork(v.lookup(SERVER)), 0
    for start, n in fork.extents:
        part = fixed[pos:pos + n * bs]
        writes += [(o, new) for o, _old, new in rp.runs(start * bs, server[pos:pos + n * bs], part)]
        pos += n * bs
    print('BTServer: start-up fix')

# 3. the launchd files
source, target = (DST, SRC) if off else (SRC, DST)
a, b, moved = v.lookup(source), v.lookup(target), 0
for name in PLISTS:
    if (b['cnid'], name) in before:
        print(name, 'is already in', target)
        continue
    rec = remove((a['cnid'], u16(name)))
    insert((b['cnid'], u16(name)), rec[:2] + struct.pack('>I', b['cnid']) + rec[6:])
    leaf, p = body((before[(a['cnid'], name)]['cnid'], ()))
    assert struct.unpack_from('>H', leaf.raw, p)[0] == 4 and struct.unpack_from('>I', leaf.raw, p + 4)[0] == a['cnid']
    struct.pack_into('>I', leaf.raw, p + 4, b['cnid'])
    moved += 1
    print(name, '->', target)
if moved:
    count(a, -moved)
    count(b, moved)

# ---- the writes, in the order they are made ----
if added:
    struct.pack_into('>I', hdr, 20, struct.unpack_from('>I', hdr, 20)[0] + added)
pos = 0
for start, n in v.alloc.extents:
    for k in range(pos, pos + n * bs, 512):
        if alloc_old[k:k + 512] != bytes(bits[k:k + 512]):
            writes.append((start * bs + k - pos, bytes(bits[k:k + 512])))
    pos += n * bs
for x in leaves:
    assert x.key(0) == Node(x.number, stock[x.number], size).key(0)
    if bytes(x.raw) != stock[x.number]:
        writes.append((v.catalog_image_offset(x.number * size), bytes(x.raw)))
if added:
    writes.append((v.catalog_image_offset(0), bytes(hdr)))
if bytes(vh) != bytes(v.header):
    writes.append((1024, bytes(vh)))
    alt = v.total_blocks * bs - 1024
    if rd(alt, 2) == v.sig:
        writes.append((alt, bytes(vh)))


def check(vol):
    here = {r['name'] for r in vol.listdir(target)}
    there = {r['name'] for r in vol.listdir(source)}
    for name in PLISTS:
        assert name in here and name not in there
        assert vol.read_file(target + '/' + name) == v_plists[name]
    if not off:
        assert vol.read_file(SERVER) == fixed
        for n, data in FILES.items():
            assert vol.read_file('%s/%s/%s' % (ETC, FOLDER, n)) == data
        assert {r['name'] for r in vol.listdir(ETC + '/' + FOLDER)} == set(FILES)
    for path in (SRC, DST, ETC):
        rec = vol.lookup(path)
        assert struct.unpack_from('>I', rec['raw'], 4)[0] == len(list(vol.listdir(path))), path
    last, n = None, 0                       # the whole catalog must still be in key order
    for _pos, leaf, o in vol._leaves(vol.catalog):
        _kl, parent, ln = struct.unpack_from('>HIH', leaf, o)
        k = (parent, struct.unpack_from('>%dH' % ln, leaf, o + 8))
        assert last is None or last < k
        last, n = k, n + 1
    assert n == struct.unpack_from('>I', vol.catalog.read(0, 512), 20)[0]
    m = vol.alloc.read()
    free = sum(bin(x ^ 255).count('1') for x in m[:vol.total_blocks >> 3])
    free += sum(1 for q in range(vol.total_blocks & ~7, vol.total_blocks) if not m[q >> 3] >> (7 - (q & 7)) & 1)
    print('catalog in order, %d records; free blocks: header %d, bitmap %d' % (n, vol.free_blocks, free))
    assert free - vol.free_blocks == free_gap


m = alloc_old
free_gap = sum(bin(x ^ 255).count('1') for x in m[:v.total_blocks >> 3]) + \
    sum(1 for q in range(v.total_blocks & ~7, v.total_blocks) if not m[q >> 3] >> (7 - (q & 7)) & 1) - v.free_blocks
v_plists = {n: v.read_file((source if (a['cnid'], n) in before else target) + '/' + n) for n in PLISTS}
check(hfs.Volume(rp.Overlay(f, writes)))
print('PLAN OK,', len(writes), 'writes')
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
