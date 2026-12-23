"""card_music.py TARGET [--write] [--app-only]   TARGET = the mounted card like G:, or the emulator's card image.
Changes ios6\\ROOTFS.HFS in place:
  1. /Applications/Music~iphone.app/Music~iphone becomes our own player (music\\out\\Music~iphone);
  2. the song is added beside it as song.mp3 (new catalog records, free blocks).
Without --write everything is planned and checked through an overlay only. Can be run again."""
import os
import struct
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path[:0] = [W + r'\wifi-panel\tools', W + r'\bt-rootfs\tools']
import hfs  # noqa: E402
import rootfs_patch as rp  # noqa: E402
from bt_enable_daemons import Node  # noqa: E402

APP = '/Applications/Music~iphone.app'
EXE = APP + '/Music~iphone'
SONG_SRC, SONG = r'song.mp3', 'song.mp3'

disk, write, app_only = sys.argv[1].rstrip('\\'), '--write' in sys.argv, '--app-only' in sys.argv
if len(disk) == 2:
    if not os.path.isfile(disk + r'\XNUNEW\zImage'):
        sys.exit('this is not the HD2 card')
    where = (disk + r'\ios6\ROOTFS.HFS', None)
elif disk.endswith('.HFS'):
    where = (disk, None)
else:
    where = (disk, 'ios6/ROOTFS.HFS')
    assert not (write and rp.qemu_running()), 'quit the emulator first'

f, total = rp.open_target(*where, False)
v = hfs.Volume(f)
assert v.sig == b'HX' and v.journal() == (False, True)
bs, writes = v.bs, []                       # (offset, new bytes), in the order they are written


def rd(at, n):
    f.seek(at)
    return f.read(n)


def replace(path, new):
    rec = v.lookup(path)
    fork = v.data_fork(rec)
    print('%s: %d -> %d of %d' % (path.rsplit('/', 1)[1], fork.size, len(new), fork.blocks * bs))
    if fork.read() == new:
        return
    assert len(new) <= fork.blocks * bs
    data, at = new.ljust(fork.blocks * bs, b'\0'), 0
    for start, n in fork.extents:
        writes.append((start * bs, data[at:at + n * bs]))
        at += n * bs
    writes.append((v.catalog_image_offset(rec['catalog_pos'] + 88), struct.pack('>Q', len(new))))


def titled(mp3, title):
    """The same mp3 with a title frame in its ID3v2.4 tag (only the copy on the card)."""
    def sync(n):
        return bytes(n >> k & 127 for k in (21, 14, 7, 0))
    assert mp3[:4] == b'ID3\x04' and not mp3[5] and b'TIT2' not in mp3[:2048]
    size = mp3[6] << 21 | mp3[7] << 14 | mp3[8] << 7 | mp3[9]
    text = b'\x03' + title.encode()
    frame = b'TIT2' + sync(len(text)) + b'\0\0' + text
    return mp3[:6] + sync(size + len(frame)) + frame + mp3[10:]


# 1. the player
PLAYER = sys.argv[sys.argv.index('--player') + 1] if '--player' in sys.argv else W + r'\music\out\Music~iphone'
exe = open(PLAYER, 'rb').read()
replace(EXE, exe)

# 2. the song
folder, song = v.lookup(APP), titled(open(SONG_SRC, 'rb').read(), os.path.splitext(os.path.basename(SONG_SRC))[0])
if app_only:
    pass
elif (folder['cnid'], SONG) in v.records():
    replace(APP + '/' + SONG, song)
else:
    need, vh = -(-len(song) // bs), bytearray(v.header)
    assert v.free_blocks > need + 512
    bits, run, start = bytearray(v.alloc.read()), 0, None
    for b in range(v.total_blocks):
        run = 0 if bits[b >> 3] >> (7 - (b & 7)) & 1 else run + 1
        if run == need:
            start = b - need + 1
            break
    assert start is not None, 'no free run'
    old_bits = bytes(bits)
    for b in range(start, start + need):
        bits[b >> 3] |= 0x80 >> (b & 7)
    cnid, files = struct.unpack_from('>I', vh, 64)[0], struct.unpack_from('>I', vh, 32)[0]
    assert all(r['cnid'] != cnid for r in v.records().values())
    units = SONG.encode('utf-16-be')
    n = len(SONG)
    head = bytearray(v.lookup(APP + '/icon.png')['raw'][:88])
    struct.pack_into('>I', head, 8, cnid)
    forks = struct.pack('>QIIII', len(song), 0, need, start, need).ljust(80, b'\0') + bytes(80)
    file_rec = struct.pack('>HIH', 6 + 2 * n, folder['cnid'], n) + units + bytes(head) + forks
    assert len(file_rec) == 8 + 2 * n + 248
    thread = struct.pack('>HIH', 6, cnid, 0) + struct.pack('>HHIH', 4, 0, folder['cnid'], n) + units

    hdr = bytearray(v.catalog.read(0, 512))
    size, node_no = struct.unpack_from('>H', hdr, 32)[0], struct.unpack_from('>I', hdr, 24)[0]
    leaves = []
    while node_no:
        raw = v.catalog.read(node_no * size, size)
        assert raw[8] == 0xFF
        leaves.append(Node(node_no, raw, size))
        node_no = struct.unpack_from('>I', raw, 0)[0]
    changed = {}
    for key, new in (((folder['cnid'], tuple(ord(c) for c in SONG)), file_rec), ((cnid, ()), thread)):
        leaf = [x for x in leaves if x.key(0) < key][-1]
        keys = [leaf.key(i) for i in range(leaf.count)]
        at = sum(1 for k in keys if k < key)
        assert at and key not in keys and leaf.free() >= len(new) + 2, ('no room in leaf', leaf.number, leaf.free())
        recs = [leaf.record(i) for i in range(leaf.count)]
        leaf.rebuild(recs[:at] + [new] + recs[at:])
        changed[leaf.number] = leaf
        print('record of %d bytes -> leaf %d position %d' % (len(new), leaf.number, at))
    fkey = (folder['parent'], tuple(ord(c) for c in folder['name']))
    leaf = [x for x in leaves if x.key(0) <= fkey][-1]
    i = [leaf.key(k) for k in range(leaf.count)].index(fkey)
    p = leaf.offsets()[i] + 2 + struct.unpack_from('>H', leaf.raw, leaf.offsets()[i])[0]
    kind, _fl, valence = struct.unpack_from('>HHI', leaf.raw, p)
    assert kind == 1 and struct.unpack_from('>I', leaf.raw, p + 8)[0] == folder['cnid']
    struct.pack_into('>I', leaf.raw, p + 4, valence + 1)
    changed[leaf.number] = leaf
    struct.pack_into('>I', hdr, 20, struct.unpack_from('>I', hdr, 20)[0] + 2)
    struct.pack_into('>I', vh, 32, files + 1)
    struct.pack_into('>I', vh, 48, v.free_blocks - need)
    struct.pack_into('>I', vh, 64, cnid + 1)

    writes.append((start * bs, song.ljust(need * bs, b'\0')))
    pos = 0
    for a, cnt in v.alloc.extents:
        old, new = old_bits[pos:pos + cnt * bs], bytes(bits[pos:pos + cnt * bs])
        for k in range(0, len(new), 512):
            if old[k:k + 512] != new[k:k + 512]:
                writes.append((a * bs + k, new[k:k + 512]))
        pos += cnt * bs
    writes += [(v.catalog_image_offset(k * size), bytes(x.raw)) for k, x in changed.items()]
    writes.append((v.catalog_image_offset(0), bytes(hdr)))
    writes.append((1024, bytes(vh)))
    alt = v.total_blocks * bs - 1024
    if rd(alt, 2) == v.sig:
        writes.append((alt, bytes(vh)))
    print('song %d bytes, %d blocks at %d, CNID %d, %d blocks free afterwards'
          % (len(song), need, start, cnid, v.free_blocks - need))


def check(vol):
    assert vol.read_file(EXE) == exe
    assert app_only or vol.read_file(APP + '/' + SONG) == song
    assert len(vol.records()) == len(v.records()) + (0 if app_only or (folder['cnid'], SONG) in v.records() else 1)
    last = None                             # the whole catalog must still be in key order
    for _pos, b, off in vol._leaves(vol.catalog):
        _kl, parent, ln = struct.unpack_from('>HIH', b, off)
        k = (parent, struct.unpack_from('>%dH' % ln, b, off + 8))
        assert last is None or last < k
        last = k
    bits = vol.alloc.read()
    free = sum(bin(x ^ 255).count('1') for x in bits[:vol.total_blocks >> 3])
    free += sum(1 for b in range(vol.total_blocks & ~7, vol.total_blocks) if not bits[b >> 3] >> (7 - (b & 7)) & 1)
    print('free blocks: header %d, bitmap %d' % (vol.free_blocks, free))


v.records()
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
