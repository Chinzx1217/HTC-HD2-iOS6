"""gen.py OUT SEED CHANGES   makes a small journaled HFSX volume and a list of changes to it, for chain_test.c.
Each change is what saving a picture (new files, sometimes a new folder) or deleting one does to the volume; W\\cydia\\tools\\hfsedit.py works them out,
and its check() reads the volume completely after every one of them. So "equal to state k" in the C test means: a volume without a fault."""
import io
import os
import random
import struct
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.dont_write_bytecode = True
sys.path[:0] = [W + r'\wifi-panel\tools', W + r'\cydia\tools']
import hfs  # noqa: E402
import hfsedit  # noqa: E402

BS, NODE, NOW = 4096, 4096, 3500000000


def node(flink, kind, height, recs, size=NODE):
    b, pos = bytearray(size), 14
    struct.pack_into('>IIBBH', b, 0, flink, 0, kind, height, len(recs))
    for i, r in enumerate(recs):
        struct.pack_into('>H', b, size - 2 * (i + 1), pos)
        b[pos:pos + len(r)] = r
        pos += len(r)
    struct.pack_into('>H', b, size - 2 * (len(recs) + 1), pos)
    return bytes(b)


def tree(blocks, key, attributes, compare, leaf):
    """an empty tree, or one with one leaf"""
    total = blocks * BS // NODE
    used = 2 if leaf else 1
    head = struct.pack('>HIIIIHHIIHIBBI', 1 if leaf else 0, 1 if leaf else 0, len(leaf), 1 if leaf else 0, 1 if leaf else 0, NODE, key, total, total - used, 0, blocks * BS, 0, compare, attributes)
    bits = bytearray(NODE - 14 - 106 - 128 - 8)
    bits[0] = 0xC0 if leaf else 0x80
    first = node(0, 1, 0, [head.ljust(106, b'\0'), bytes(128), bytes(bits)])
    return (first + (node(0, 0xFF, 1, leaf) if leaf else b'')).ljust(blocks * BS, b'\0')


def fork(size, start, blocks):
    return struct.pack('>QIIII', size, BS, blocks, start, blocks).ljust(80, b'\0')


def volume(blocks, journal, catalog):
    """bytes of a clean, empty, journaled volume"""
    out, bits = bytearray(blocks * BS), bytearray(BS)
    at = dict(alloc=(1, 1), ext=(2, 4), cat=(6, catalog))
    info = 6 + catalog
    jat, jn = info + 1, journal // BS
    for b in list(range(jat + jn)) + [blocks - 1]:
        bits[b >> 3] |= 0x80 >> (b & 7)
    root = struct.pack('>HHII5IIIBBHI', 1, 0x10, 0, 2, NOW, NOW, NOW, NOW, 0, 501, 501, 0, 0, 0o040750, 0) + bytes(40)
    name = 'Media'.encode('utf-16-be')
    leaf = [struct.pack('>HIH', 6 + len(name), 1, 5) + name + root, struct.pack('>HIH', 6, 2, 0) + struct.pack('>HHIH', 3, 0, 1, 5) + name]
    out[BS:2 * BS] = bits
    out[2 * BS:6 * BS] = tree(4, 10, 2, 0, [])
    out[6 * BS:info * BS] = tree(catalog, 516, 6, 0xBC, leaf)
    out[info * BS:info * BS + 52] = struct.pack('>I32sQQ', 1 | 4, b'', jat * BS, journal)
    vh = bytearray(512)
    struct.pack_into('>2sHI4sI5IIIIIIIIIIQ', vh, 0, b'HX', 5, 1 << 8 | 1 << 13, b'HFSJ', info, NOW, NOW, 0, NOW, 0, 0, BS, blocks, blocks - jat - jn - 1, jat + jn, BS, BS, 16, 1, 1)
    vh[112:192], vh[192:272], vh[272:352] = fork(BS, *at['alloc']), fork(4 * BS, *at['ext']), fork(catalog * BS, *at['cat'])
    out[1024:1536] = out[-1024:-512] = vh
    f = io.BytesIO(out)
    edit = hfsedit.Edit(hfs.Volume(f))
    for name, start, n, size in (('.journal', jat, jn, journal), ('.journal_info_block', info, 1, BS)):
        edit.add(2, name, None, 0, 0, 0o100400, b'jrnlhfs+' + struct.pack('>H', 0x5000) + bytes(6), (start, n), size)
    for o, d in edit.writes(False):
        f.seek(o)
        f.write(d)
    return f, info, jat


def main(out, seed, changes):
    r = random.Random(seed)
    journal = 512 << 10
    f, info, jat = volume(6144, journal, 64)
    hfsedit.check(hfs.Volume(f))
    first = bytes(f.getbuffer())
    lines, live, folder, folders, count = [], [], None, 0, 0
    for k in range(changes):
        e = hfsedit.Edit(hfs.Volume(f))
        e.now = NOW + k + 1
        e.hand = r.randrange(6144) if r.random() < .5 else 0
        gone, new = 0xFFFFFFFF, 0xFFFFFFFF
        if folder is None or (r.random() < .04 and folders < 20):
            folder = e.mkdir(2 if folder is None else folder, '%dAPPLE' % (100 + folders), 501, 501, 0o755)
            folders += 1
        elif live and (r.random() < .2 or e.v.free_blocks < 700):
            i = r.randrange(len(live))
            if e.remove(live[i][0]):
                gone = live.pop(i)[1]
        if gone == 0xFFFFFFFF:
            name = 'IMG_%04d.%s' % (k + 1, r.choice(('JPG', 'PNG', 'THM')))
            size = r.choice((r.randrange(1, 9000), r.randrange(20000, 120000), r.randrange(200000, 400000)))
            e.add(folder, name, r.randbytes(size), 501, 501, 0o100644)
            new, count = count, count + 1
        writes = e.writes()
        assert len(e.data) <= 1
        data, metas = (writes[0], writes[1:]) if e.data else (None, writes)
        for o, d in writes:
            f.seek(o)
            f.write(d)
        v = hfs.Volume(f)
        hfsedit.check(v)
        if new != 0xFFFFFFFF:
            path, up = name, folder                          # the path of the picture, for deleting it later
            while up != 2:
                up, n = e.by_id[up]
                path = n + '/' + path
            live.append((path, new))
        line = struct.pack('<5I', len(metas), new, gone, data[0] // 512 if data else 0, len(data[1]) if data else 0)
        for o, d in metas:
            assert o % 512 == 0 and len(d) % 512 == 0
            line += struct.pack('<II', o // 512, len(d)) + d
        lines.append(line + (data[1] if data else b''))
    with open(out, 'wb') as g:
        g.write(struct.pack('<IIQQII', len(first) // 512, info * BS // 512, jat * BS, journal, len(lines), 0).ljust(512, b'\0') + first + b''.join(lines))
    print('%d changes, %d pictures, %d deleted, %d folders; every state read completely and found good' % (len(lines), count, count - len(live), folders))


main(sys.argv[1], int(sys.argv[2]), int(sys.argv[3]))
