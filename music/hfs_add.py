"""Add files and folders to an HFSX volume (ROOTFS.HFS) without mounting it.

Real catalog B-tree inserts: a full node is split, index nodes and the node map follow. New entries get
new catalog IDs, so nothing depends on gaps between the old ones. Nothing is written here: a Changes
object collects the writes; plan() returns a volume with them laid over it, commit() makes them.

    c = Changes(f)                       f = rootfs_patch.open_target(...)[0]
    c.folder('/a/b', like='/a')          c.file('/a/b/x.mp3', data, uid=501, gid=501, mode=0o644)
    c.replace('/usr/x', data)            same blocks, must fit
    c.finish(); check(c, c.plan()); c.commit(f_writable)
"""
import os
import struct
import sys
import time
import unicodedata

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path[:0] = [p for p in (W + r'\wifi-panel\tools',) if p not in sys.path]
import hfs  # noqa: E402
import rootfs_patch as rp  # noqa: E402


class Refused(Exception):
    pass


def units(name):
    return struct.unpack('>%dH' % (len(name.encode('utf-16-be')) // 2), name.encode('utf-16-be'))


def hfs_name(name, limit=100):
    """decomposed as HFS+ stores it (some ranges stay composed), no path separators, not too long"""
    out = ''
    for ch in name:
        o = ord(ch)
        keep = 0x2000 <= o <= 0x2FFF or 0xF900 <= o <= 0xFAFF or 0x2F800 <= o <= 0x2FAFF
        out += ch if keep else unicodedata.normalize('NFD', ch)
    out = unicodedata.normalize('NFD', out) if not any(0x2000 <= ord(c) <= 0x2FFF or 0xF900 <= ord(c) <= 0xFAFF for c in out) else out
    out = out.replace('/', '_').replace(':', '_').lstrip('.')
    stem, ext = os.path.splitext(out)
    while len(units(stem + ext)) > limit:
        stem = stem[:-1]
    return stem.rstrip() + ext


def key_of(rec):
    _kl, parent, n = struct.unpack_from('>HIH', rec)
    return parent, struct.unpack_from('>%dH' % n, rec, 8)


def key_bytes(parent, name=''):
    u = units(name)
    return struct.pack('>HIH', 6 + 2 * len(u), parent, len(u)) + struct.pack('>%dH' % len(u), *u)


class Tree:
    """the catalog B-tree, nodes read when needed"""

    def __init__(self, vol):
        self.v = vol
        head = vol.catalog.read(0, 512)
        self.size = struct.unpack_from('>H', head, 32)[0]
        self.header = bytearray(vol.catalog.read(0, self.size))
        self.nodes, self.dirty = {}, set()
        if self.header[8] != 1 or self.header[51] != 0xBC or not struct.unpack_from('>I', self.header, 52)[0] & 4:
            raise Refused('the catalog is not an HFSX one with variable index keys')
        o = struct.unpack_from('>4H', self.header, self.size - 8)          # record offsets, last one first: free, map, user, header
        self.map_at, self.map_end = o[1], o[0]

    def get(self, fmt, at):
        return struct.unpack_from(fmt, self.header, at)[0]

    def add(self, fmt, at, n):
        struct.pack_into(fmt, self.header, at, self.get(fmt, at) + n)

    def node(self, n):
        """[fLink, bLink, kind, height, [records]]"""
        if n not in self.nodes:
            raw = self.v.catalog.read(n * self.size, self.size)
            f, b, kind, height, count = struct.unpack_from('>IIBBH', raw)
            at = [struct.unpack_from('>H', raw, self.size - 2 * (i + 1))[0] for i in range(count + 1)]
            self.nodes[n] = [f, b, kind, height, [raw[at[i]:at[i + 1]] for i in range(count)]]
        return self.nodes[n]

    def room(self, recs):
        return self.size - 14 - sum(map(len, recs)) - 2 * (len(recs) + 1)

    def raw(self, n):
        f, b, kind, height, recs = self.nodes[n]
        out = bytearray(struct.pack('>IIBBHH', f, b, kind, height, len(recs), 0) + b''.join(recs)).ljust(self.size, b'\0')
        pos = 14
        for i in range(len(recs) + 1):
            struct.pack_into('>H', out, self.size - 2 * (i + 1), pos)
            pos += len(recs[i]) if i < len(recs) else 0
        return bytes(out)

    def new_node(self, kind, height, recs):
        for n in range(min(self.get('>I', 36), (self.map_end - self.map_at) * 8)):
            at, bit = self.map_at + (n >> 3), 0x80 >> (n & 7)
            if not self.header[at] & bit:
                self.header[at] |= bit
                self.add('>I', 40, -1)
                self.nodes[n] = [0, 0, kind, height, recs]
                self.dirty.add(n)
                return n
        raise Refused('no free node in the catalog')

    def find(self, key):
        """(leaf, position of the last record <= key, way down)"""
        n, way = self.get('>I', 16), []
        while True:
            node = self.node(n)
            i = -1
            for i, r in enumerate(node[4]):
                if key_of(r) > key:
                    i -= 1
                    break
            if i < 0:
                raise Refused('key before the first record')
            if node[2] == 0xFF:
                return n, i, way
            way.append((n, i))
            r = node[4][i]
            n = struct.unpack_from('>I', r, 2 + struct.unpack_from('>H', r)[0])[0]

    def insert(self, rec):
        n, i, way = self.find(key_of(rec))
        if key_of(self.node(n)[4][i]) == key_of(rec):
            raise Refused('the name is there already')
        self.put(n, i + 1, rec, way)
        self.add('>I', 20, 1)

    def put(self, n, pos, rec, way):
        node = self.node(n)
        recs = node[4][:pos] + [rec] + node[4][pos:]
        self.dirty.add(n)
        if self.room(recs) >= 0:
            node[4] = recs
            return
        if pos == len(recs) - 1 and not node[0]:
            cut = pos                                                       # at the right end: leave the full node full
        else:
            half, cut = sum(map(len, recs)) // 2, 0
            while cut < len(recs) - 1 and sum(map(len, recs[:cut + 1])) <= half:
                cut += 1
            cut = max(cut, 1)
        node[4] = recs[:cut]
        new = self.new_node(node[2], node[3], recs[cut:])
        assert self.room(recs[:cut]) >= 0 and self.room(recs[cut:]) >= 0
        self.nodes[new][:2] = [node[0], n]
        if node[0]:
            self.node(node[0])[1] = new
            self.dirty.add(node[0])
        elif node[2] == 0xFF:
            struct.pack_into('>I', self.header, 28, new)
        node[0] = new

        def pointer(r, child):
            return bytes(r[:2 + struct.unpack_from('>H', r)[0]]) + struct.pack('>I', child)
        if way:
            up, at = way[-1]
            self.put(up, at + 1, pointer(recs[cut], new), way[:-1])
        else:
            root = self.new_node(0, node[3] + 1, [pointer(recs[0], n), pointer(recs[cut], new)])
            struct.pack_into('>HI', self.header, 14, node[3] + 1, root)

    def change(self, key, patch):
        """patch(bytearray of the record data) on an existing record, same length"""
        n, i, _way = self.find(key)
        rec = bytearray(self.node(n)[4][i])
        assert key_of(rec) == key
        o = 2 + struct.unpack_from('>H', rec)[0]
        data = rec[o:]
        patch(data)
        assert len(data) == len(rec) - o
        self.node(n)[4][i] = bytes(rec[:o] + data)
        self.dirty.add(n)


class Changes:
    def __init__(self, f):
        self.f = f
        self.v = hfs.Volume(f)
        if self.v.sig != b'HX' or self.v.journal() != (False, True):
            raise Refused('not the expected kind of volume')
        self.bs, self.tree = self.v.bs, Tree(self.v)
        self.old_bits = self.v.alloc.read()
        self.bits, self.vh = bytearray(self.old_bits), bytearray(self.v.header)
        self.fresh, self.writes = [], []            # into blocks that were free; everything else
        self.made, self.replaced, self.added_blocks = {}, {}, 0
        self.now = int(time.time()) + 2082844800

    def field(self, at, n):
        struct.pack_into('>I', self.vh, at, struct.unpack_from('>I', self.vh, at)[0] + n)

    @property
    def free(self):
        return struct.unpack_from('>I', self.vh, 48)[0]

    def look(self, path):
        path = path.rstrip('/')
        if path in self.made:
            return self.made[path]
        try:
            r = self.v.lookup(path)
        except (FileNotFoundError, NotADirectoryError):
            return None
        return dict(cnid=r['cnid'], type=r['type'], parent=r['parent'], name=r['name'])

    def _entry(self, path, folder, uid, gid, mode, forks=b''):
        above, name = path.rsplit('/', 1)
        up = self.look(above)
        if not up or up['type'] != 1:
            raise Refused('no folder ' + above)
        cnid = struct.unpack_from('>I', self.vh, 64)[0]
        self.field(64, 1)
        self.field(36 if folder else 32, 1)
        head = struct.pack('>HHII5I', 1 if folder else 2, 0x10 if folder else 2, 0, cnid, *([self.now] * 4), 0)
        head += struct.pack('>IIBBHI', uid, gid, 0, 0, (0o40000 if folder else 0o100000) | mode, 0 if folder else 1)
        head = head.ljust(88, b'\0')
        n = len(units(name))
        self.tree.insert(key_bytes(up['cnid'], name) + head + forks)
        self.tree.insert(key_bytes(cnid) + struct.pack('>HHIH', 3 if folder else 4, 0, up['cnid'], n) + key_bytes(0, name)[8:])

        def bump(d):
            assert struct.unpack_from('>I', d, 8)[0] == up['cnid']
            struct.pack_into('>I', d, 4, struct.unpack_from('>I', d, 4)[0] + 1)
            struct.pack_into('>II', d, 16, self.now, self.now)
            if folder and struct.unpack_from('>H', d, 2)[0] & 0x10:
                struct.pack_into('>I', d, 84, struct.unpack_from('>I', d, 84)[0] + 1)
        self.tree.change((up['parent'], units(up['name'])), bump)
        self.made[path] = dict(cnid=cnid, type=1 if folder else 2, parent=up['cnid'], name=name)

    def folder(self, path, uid, gid, mode=0o755):
        r = self.look(path)
        if r:
            if r['type'] != 1:
                raise Refused(path + ' is a file')
            return
        self._entry(path, True, uid, gid, mode)

    def take(self, need):
        """[(start, blocks)], one piece if possible, eight at most"""
        runs, run, one = [], 0, None
        for b in range(self.v.total_blocks + 1):
            if b < self.v.total_blocks and not self.bits[b >> 3] >> (7 - (b & 7)) & 1:
                run += 1
                if run == need:
                    one = b - need + 1
                    break
            elif run:
                runs.append((run, b - run))
                run = 0
        if one is not None:
            runs = [(need, one)]
        else:
            left, pieces = need, sorted(runs, reverse=True)[:8]
            runs = []
            for n, start in pieces:
                if left:
                    runs.append((min(n, left), start))
                    left -= runs[-1][0]
            if left:
                raise Refused('no room for %d blocks in eight pieces' % need)
        for n, start in runs:
            for b in range(start, start + n):
                assert not self.bits[b >> 3] & 0x80 >> (b & 7)
                self.bits[b >> 3] |= 0x80 >> (b & 7)
        return [(start, n) for n, start in runs]

    def file(self, path, data, uid, gid, mode):
        if self.look(path):
            raise Refused(path + ' is there already')
        need = -(-len(data) // self.bs)
        if self.free < need:
            raise Refused('no room for ' + path)
        ext = self.take(need) if need else []
        at = 0
        for start, n in ext:
            self.fresh.append((start * self.bs, data[at:at + n * self.bs].ljust(n * self.bs, b'\0')))
            at += n * self.bs
        self.field(48, -need)
        self.added_blocks += need
        fork = struct.pack('>QII', len(data), 0, need) + b''.join(struct.pack('>II', *e) for e in ext)
        self._entry(path, False, uid, gid, mode, fork.ljust(80, b'\0') + bytes(80))
        self.made[path]['data'] = data

    def replace(self, path, data):
        rec = self.v.lookup(path)
        fork = self.v.data_fork(rec)
        if fork.read() == data:
            self.replaced[path] = data
            return False
        if len(data) > fork.blocks * self.bs:
            raise Refused('%s: %d bytes do not fit its %d' % (path, len(data), fork.blocks * self.bs))
        self.replaced[path] = data
        whole, at = data.ljust(fork.blocks * self.bs, b'\0'), 0
        for start, n in fork.extents:
            self.writes.append((start * self.bs, whole[at:at + n * self.bs]))
            at += n * self.bs

        def size(d):
            struct.pack_into('>Q', d, 88, len(data))
        self.tree.change((rec['parent'], units(rec['name'])), size)
        return True

    def finish(self):
        """bitmap, catalog, header, in this order after the contents"""
        pos = 0
        for start, n in self.v.alloc.extents:
            for k in range(pos, pos + n * self.bs, 512):
                if self.old_bits[k:k + 512] != self.bits[k:k + 512]:
                    self.writes.append((start * self.bs + k - pos, bytes(self.bits[k:k + 512])))
            pos += n * self.bs
        size = self.tree.size
        for n in sorted(self.tree.dirty):
            raw = self.tree.raw(n)
            if raw != self.v.catalog.read(n * size, size):
                self.writes.append((self.v.catalog_image_offset(n * size), raw))
        if bytes(self.tree.header) != self.v.catalog.read(0, size):
            self.writes.append((self.v.catalog_image_offset(0), bytes(self.tree.header)))
        if bytes(self.vh) != self.v.header:
            self.writes.append((1024, bytes(self.vh)))
            alt = self.v.total_blocks * self.bs - 1024
            self.f.seek(alt)
            if self.f.read(2) == self.v.sig:
                self.writes.append((alt, bytes(self.vh)))

    def plan(self):
        return hfs.Volume(rp.Overlay(self.f, self.fresh + self.writes))

    def commit(self, f):
        """f = the target opened for writing. What was in free blocks before is not worth a place in the undo journal."""
        direct = getattr(f, 'f', f) if type(f).__name__ == 'Journaled' else f
        for at, new in self.fresh:
            direct.seek(at)
            direct.write(new)
        direct.flush()
        for at, new in self.writes:
            f.seek(at)
            f.write(new)
        f.flush()
        if hasattr(direct, 'fileno'):
            os.fsync(direct.fileno())


def tree_check(v):
    """every node from the root down: order, links, first keys, node map, counts; returns the number of leaf records"""
    t = Tree(v)
    seen, leaves, chains = {0}, 0, {}

    def down(n, height, low):
        nonlocal leaves
        assert n not in seen
        seen.add(n)
        node = t.node(n)
        assert node[3] == height and node[4] and t.room(node[4]) >= 0
        keys = [key_of(r) for r in node[4]]
        assert keys == sorted(set(keys)) and (low is None or keys[0] == low)
        chains.setdefault(height, []).append((n, node[0], node[1], keys[0], keys[-1]))
        if node[2] == 0xFF:
            assert height == 1
            leaves += len(keys)
            return
        assert node[2] == 0 and height > 1
        for r, k in zip(node[4], keys):
            down(struct.unpack_from('>I', r, 2 + struct.unpack_from('>H', r)[0])[0], height - 1, k)
    down(t.get('>I', 16), t.get('>H', 14), None)
    for c in chains.values():
        for a, b in zip([(0, c[0][0], 0, None, None)] + c, c + [(0, 0, c[-1][0], None, None)]):
            assert a[1] == b[0] and b[2] == a[0]
            assert a[4] is None or b[3] is None or a[4] < b[3]
    assert (chains[1][0][0], chains[1][-1][0]) == (t.get('>I', 24), t.get('>I', 28)) and leaves == t.get('>I', 20)
    m = t.header[t.map_at:t.map_end]
    used = {n for n in range(min(t.get('>I', 36), len(m) * 8)) if m[n >> 3] >> (7 - (n & 7)) & 1}
    assert seen == used and t.get('>I', 36) - len(used) == t.get('>I', 40), (len(seen), len(used))
    return leaves


def bitmap_free(v):
    m = v.alloc.read()
    return sum(bin(x ^ 255).count('1') for x in m[:v.total_blocks >> 3]) + \
        sum(1 for q in range(v.total_blocks & ~7, v.total_blocks) if not m[q >> 3] >> (7 - (q & 7)) & 1)


def check(c, v):
    """the volume v is the old one of c plus exactly what c did"""
    n = tree_check(v)
    old, new = c.v.records(), v.records()
    changed = {(r['parent'], r['name']) for r in (c.look(p) for p in c.replaced)}
    for p in c.made:
        r = c.look(p.rsplit('/', 1)[0])
        changed.add((r['parent'], r['name']))
    for k, r in old.items():
        assert new[k]['raw'] == r['raw'] or k in changed, k
    ours = {(r['parent'], r['name']) for r in c.made.values()}
    assert set(new) == set(old) | ours and len(new) == len(old) + len(ours)
    for p, r in c.made.items():
        assert v.lookup(p)['cnid'] == r['cnid']
        if r['type'] == 2:
            assert v.read_file(p) == r['data'], p
    for p, data in c.replaced.items():
        assert v.read_file(p) == data, p
    owned = [b for p, r in c.made.items() if r['type'] == 2 for a, cnt in v.data_fork(v.lookup(p)).extents for b in range(a, a + cnt)]
    assert len(owned) == len(set(owned)) == c.added_blocks and all(not c.old_bits[b >> 3] >> (7 - (b & 7)) & 1 for b in owned)
    for p in {p.rsplit('/', 1)[0] for p in c.made} | {p for p, r in c.made.items() if r['type'] == 1}:
        inside = v.listdir(p)
        raw = v.lookup(p)['raw']
        assert struct.unpack_from('>I', raw, 4)[0] == len(inside), p
        assert not raw[3] & 0x10 or struct.unpack_from('>I', raw, 84)[0] == sum(r['type'] == 1 for r in inside), p
    assert v.free_blocks == c.v.free_blocks - c.added_blocks and bitmap_free(v) - v.free_blocks == bitmap_free(c.v) - c.v.free_blocks
    files, folders = struct.unpack_from('>II', v.header, 32)
    was = struct.unpack_from('>II', c.v.header, 32)
    assert files - was[0] == sum(r['type'] == 2 for r in c.made.values()) and folders - was[1] == sum(r['type'] == 1 for r in c.made.values())
    assert max(r['cnid'] for r in new.values()) < struct.unpack_from('>I', v.header, 64)[0]
    return n
