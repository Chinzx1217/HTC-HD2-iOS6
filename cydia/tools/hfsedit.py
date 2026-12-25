"""Adds and removes files and folders in an HFSX volume (binary key order), with B-tree splits. Everything is planned in memory;
Edit.writes() gives the (offset, bytes) in the order in which they have to be made. check() reads a volume completely and stops at any fault.
Used by persist.py (the two journal files) and card_cydia.py."""
import os
import struct
import sys
import time

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path[:0] = [W + r'\wifi-panel\tools']
import hfs  # noqa: E402

LEAF, INDEX = 0xFF, 0


def units(name):
    return struct.unpack('>%dH' % len(name), name.encode('utf-16-be'))


def key_bytes(key):
    parent, name = key
    return struct.pack('>HIH', 6 + 2 * len(name), parent, len(name)) + struct.pack('>%dH' % len(name), *name)


def key_of(rec):
    _kl, parent, n = struct.unpack_from('>HIH', rec)
    return parent, struct.unpack_from('>%dH' % n, rec, 8)


class Tree:
    """the catalog B-tree"""

    def __init__(self, vol):
        self.v, self.nodes, self.dirty = vol, {}, set()
        head = vol.catalog.read(0, 512)
        self.size = struct.unpack_from('>H', head, 32)[0]
        self.head = bytearray(vol.catalog.read(0, self.size))
        self.depth, self.root, self.leaf_records, self.first, self.last = struct.unpack_from('>HIIII', head, 14)
        self.total, self.free = struct.unpack_from('>II', head, 36)
        self.map_at, self.map_end = (struct.unpack_from('>H', self.head, self.size - 2 * k)[0] for k in (3, 4))
        assert head[51] == 0xBC and struct.unpack_from('>I', head, 52)[0] & 6 == 6 and self.total <= 8 * (self.map_end - self.map_at)

    def node(self, n):
        """[fLink, bLink, kind, height, [records]]"""
        if n not in self.nodes:
            raw = self.v.catalog.read(n * self.size, self.size)
            f, b, kind, height, count = struct.unpack_from('>IIBBH', raw)
            o = [struct.unpack_from('>H', raw, self.size - 2 * (i + 1))[0] for i in range(count + 1)]
            self.nodes[n] = [f, b, kind, height, [raw[o[i]:o[i + 1]] for i in range(count)]]
        return self.nodes[n]

    def raw(self, n):
        f, b, kind, height, recs = self.nodes[n]
        out, pos = bytearray(self.size), 14
        struct.pack_into('>IIBBH', out, 0, f, b, kind, height, len(recs))
        for i, r in enumerate(recs):
            struct.pack_into('>H', out, self.size - 2 * (i + 1), pos)
            out[pos:pos + len(r)] = r
            pos += len(r)
        struct.pack_into('>H', out, self.size - 2 * (len(recs) + 1), pos)
        assert pos <= self.size - 2 * (len(recs) + 1)
        return bytes(out)

    def fits(self, recs):
        return 14 + sum(map(len, recs)) + 2 * (len(recs) + 1) <= self.size

    def new_node(self, *content):
        for n in range(self.total):
            at, bit = self.map_at + (n >> 3), 0x80 >> (n & 7)
            if not self.head[at] & bit:
                self.head[at] |= bit
                self.free -= 1
                self.nodes[n] = list(content)
                self.dirty.add(n)
                return n
        sys.exit('STOP: the catalog has no free node left; nothing written')

    def path(self, key):
        """[(node, position of the last record with a key <= key)] from the root to the leaf"""
        out, n = [], self.root
        while True:
            node = self.node(n)
            at = sum(1 for r in node[4] if key_of(r) <= key) - 1
            out.append((n, at))
            if node[2] == LEAF:
                return out
            assert node[2] == INDEX and at >= 0
            n = struct.unpack('>I', node[4][at][-4:])[0]

    def insert(self, key, record):
        path = self.path(key)
        n, at = path.pop()
        assert at >= 0 and key_of(self.node(n)[4][at]) != key, key
        self.put(path, n, at + 1, key_bytes(key) + record)
        self.leaf_records += 1

    def put(self, path, n, at, rec):
        node = self.node(n)
        node[4].insert(at, rec)
        self.dirty.add(n)
        if self.fits(node[4]):
            return
        recs = node[4]                                  # split: a run at the end goes into a node of its own, else by halves
        cut = len(recs) - 1 if at == len(recs) - 1 else next(i for i in range(1, len(recs)) if sum(map(len, recs[:i])) * 2 >= sum(map(len, recs)))
        node[4], right = recs[:cut], recs[cut:]
        assert self.fits(node[4]) and self.fits(right)
        r = self.new_node(node[0], n, node[2], node[3], right)
        if node[0]:
            self.node(node[0])[1] = r
            self.dirty.add(node[0])
        elif node[2] == LEAF:
            self.last = r
        node[0] = r
        up = key_bytes(key_of(right[0])) + struct.pack('>I', r)
        if path:
            parent, pos = path[-1]
            self.put(path[:-1], parent, pos + 1, up)
        else:
            self.root = self.new_node(0, 0, INDEX, node[3] + 1, [key_bytes(key_of(node[4][0])) + struct.pack('>I', n), up])
            self.depth += 1

    def change(self, key, record):
        n, at = self.path(key)[-1]
        node = self.node(n)
        assert key_of(node[4][at]) == key and len(node[4][at]) == len(key_bytes(key)) + len(record)
        node[4][at] = key_bytes(key) + record
        self.dirty.add(n)

    def delete(self, key):
        """only where the leaf keeps its first record, so no index changes"""
        n, at = self.path(key)[-1]
        node = self.node(n)
        assert key_of(node[4][at]) == key
        if at == 0:
            return False
        del node[4][at]
        self.dirty.add(n)
        self.leaf_records -= 1
        return True

    def writes(self):
        struct.pack_into('>HIIII', self.head, 14, self.depth, self.root, self.leaf_records, self.first, self.last)
        struct.pack_into('>I', self.head, 40, self.free)
        return [(self.v.catalog_image_offset(n * self.size), self.raw(n)) for n in sorted(self.dirty)] + [(self.v.catalog_image_offset(0), bytes(self.head))]


class Edit:
    def __init__(self, vol, bits=None):
        self.v, self.tree, self.vh, self.recs = vol, Tree(vol), bytearray(vol.header), dict(vol.records())
        self.by_id = {r['cnid']: k for k, r in self.recs.items() if r['type'] == 1}
        self.old_bits = vol.alloc.read()
        self.bits, self.hand, self.data = bytearray(bits if bits is not None else self.old_bits), 0, []
        self.now = (int(time.time()) + 2082844800) & 0xFFFFFFFF

    def count(self, at, more):
        struct.pack_into('>I', self.vh, at, struct.unpack_from('>I', self.vh, at)[0] + more)

    def new_id(self):
        n = struct.unpack_from('>I', self.vh, 64)[0]
        assert 16 <= n < 0xFFFFFFF0
        self.count(64, 1)
        return n

    def take(self, n):
        for start in (self.hand, 0):
            run = 0
            for b in range(start, self.v.total_blocks):
                run = 0 if self.bits[b >> 3] >> (7 - (b & 7)) & 1 else run + 1
                if run == n:
                    first = b - n + 1
                    for k in range(first, b + 1):
                        self.bits[k >> 3] |= 0x80 >> (k & 7)
                    self.hand = b + 1
                    self.count(48, -n)
                    return first
        sys.exit('STOP: no free run of %d blocks; nothing written' % n)

    def find(self, path):
        """(record, real path); follows links as the phone would"""
        parent, rec, parts, real = 2, None, [x for x in path.split('/') if x not in ('', '.')], ''
        for i, x in enumerate(parts):
            if x == '..':                                    # after a link: 'real' has no links in it
                return self.find(real.rpartition('/')[0] + '/' + '/'.join(parts[i + 1:]))
            rec = self.recs.get((parent, x))
            if rec is None:
                return None, None
            if rec['type'] == 2 and struct.unpack_from('>H', rec['raw'], 42)[0] & 0o170000 == 0o120000:
                to = (rec['data'] if 'data' in rec else self.v.data_fork(rec).read()).decode()
                return self.find((to if to.startswith('/') else real + '/' + to) + '/' + '/'.join(parts[i + 1:]))
            real += '/' + x
            parent = rec['cnid']
        return rec, real

    def head(self, kind, flags, cnid, uid, gid, mode, special, count=0):
        d = self.now
        return struct.pack('>HHII5IIIBBHI', kind, flags, count, cnid, d, d, d, d, 0, uid, gid, 0, 0, mode, special)

    def link_in(self, parent, name, cnid, raw, thread, **more):
        self.tree.insert((parent, units(name)), raw)
        self.tree.insert((cnid, ()), struct.pack('>HHIH', thread, 0, parent, len(name)) + name.encode('utf-16-be'))
        self.recs[(parent, name)] = dict(type=1 if thread == 3 else 2, parent=parent, name=name, cnid=cnid, raw=raw, **more)
        self.parent(parent, 1, thread == 3)

    def parent(self, cnid, more, folder):
        k = self.by_id[cnid]
        rec, raw = self.recs[k], bytearray(self.recs[k]['raw'])
        struct.pack_into('>I', raw, 4, struct.unpack_from('>I', raw, 4)[0] + more)
        if folder and raw[3] & 0x10:
            struct.pack_into('>I', raw, 84, struct.unpack_from('>I', raw, 84)[0] + more)
        if cnid != 2:
            struct.pack_into('>I', raw, 16, self.now)
        self.recs[k] = dict(rec, raw=bytes(raw))
        self.tree.change((k[0], units(k[1])), bytes(raw))

    def mkdir(self, parent, name, uid, gid, mode):
        cnid = self.new_id()
        raw = self.head(1, 0x10, cnid, uid, gid, 0o040000 | mode & 0o7777, 0) + bytes(40)
        assert len(raw) == 88
        self.link_in(parent, name, cnid, raw, 3)
        self.by_id[cnid] = (parent, name)
        self.count(36, 1)
        return cnid

    def add(self, parent, name, data, uid, gid, mode, finder=bytes(16), extent=None, size=None):
        """a file; mode with its type bits. extent = (first block, blocks) that belong to it already"""
        cnid, bs = self.new_id(), self.v.bs
        if extent is None:
            n = -(-len(data) // bs)
            extent, size = (self.take(n) if n else 0, n), len(data)
            if n:
                self.data.append((extent[0] * bs, data.ljust(n * bs, b'\0')))
        fork = struct.pack('>QIIII', size, 0, extent[1], *extent).ljust(80, b'\0')
        raw = self.head(2, 0x02, cnid, uid, gid, mode, 1) + finder + bytes(24) + fork + bytes(80)
        assert len(raw) == 248
        self.link_in(parent, name, cnid, raw, 4, data=data)
        self.count(32, 1)
        return cnid

    def symlink(self, parent, name, to, uid, gid):
        return self.add(parent, name, to.encode(), uid, gid, 0o120777, b'slnkrhap' + bytes(8))

    def remove(self, path):
        """a plain file; False when that needs a change of the index"""
        rec, _real = self.find(path)
        assert rec['type'] == 2 and struct.unpack_from('>I', rec['raw'], 44)[0] <= 1
        fork = self.v.data_fork(rec)
        if fork.blocks and sum(n for _a, n in fork.extents[:8]) != fork.blocks:
            return False
        if self.tree.path((rec['cnid'], ()))[-1][1] == 0 or self.tree.path((rec['parent'], units(rec['name'])))[-1][1] == 0:
            return False
        assert self.tree.delete((rec['parent'], units(rec['name']))) and self.tree.delete((rec['cnid'], ()))
        for a, n in fork.extents:
            for b in range(a, a + n):
                self.bits[b >> 3] &= ~(0x80 >> (b & 7)) & 255
            self.count(48, n)
        del self.recs[(rec['parent'], rec['name'])]
        self.parent(rec['parent'], -1, False)
        self.count(32, -1)
        return True

    def writes(self, bitmap=True):
        """contents, bitmap, catalog, volume headers"""
        out, bs = list(self.data), self.v.bs
        if bitmap:
            pos = 0
            for a, n in self.v.alloc.extents:
                for k in range(pos, pos + n * bs, 512):
                    if self.old_bits[k:k + 512] != self.bits[k:k + 512]:
                        out.append((a * bs + k - pos, bytes(self.bits[k:k + 512])))
                pos += n * bs
        out += self.tree.writes()
        struct.pack_into('>I', self.vh, 20, self.now)
        return out + [(1024, bytes(self.vh)), (self.v.total_blocks * bs - 1024, bytes(self.vh))]


def check(vol):
    """the whole catalog: order, links, index, counts, threads, folder counts, and every block of a file taken and owned once"""
    t = Tree(vol)
    used, records, threads, level = {0}, 0, {}, [t.root]
    for height in range(t.depth, 0, -1):
        below, last, before = [], None, 0
        for i, n in enumerate(level):
            f, b, kind, h, recs = t.node(n)
            assert h == height and kind == (LEAF if height == 1 else INDEX) and b == before and f == (level[i + 1] if i + 1 < len(level) else 0) and n not in used, n
            used.add(n)
            before = n
            for r in recs:
                k = key_of(r)
                assert last is None or last < k
                last = k
                if height > 1:
                    child = struct.unpack('>I', r[-4:])[0]
                    assert key_of(t.node(child)[4][0]) == k, (n, child)
                    below.append(child)
                else:
                    records += 1
                    p = 2 + struct.unpack_from('>H', r)[0]
                    if struct.unpack_from('>H', r, p)[0] in (3, 4):
                        up, un = struct.unpack_from('>IH', r, p + 4)
                        threads[k[0]] = (up, r[p + 10:p + 10 + 2 * un].decode('utf-16-be'))
        if height == 1:
            assert (level[0], level[-1]) == (t.first, t.last)
        level = below
    taken = {n for n in range(t.total) if t.head[t.map_at + (n >> 3)] >> (7 - (n & 7)) & 1}
    assert taken == used and t.free == t.total - len(used) and records == t.leaf_records
    recs, items, folders = vol.records(), {}, {}
    assert len({r['cnid'] for r in recs.values()}) == len(recs)
    for r in recs.values():
        items[r['parent']] = items.get(r['parent'], 0) + 1
        folders[r['parent']] = folders.get(r['parent'], 0) + (r['type'] == 1)
        assert threads.get(r['cnid'], (r['parent'], r['name'])) == (r['parent'], r['name'])
        assert r['type'] == 2 or r['cnid'] in threads
    owner = bytearray(vol.total_blocks)
    for r in recs.values():
        if r['type'] == 1:
            assert struct.unpack_from('>I', r['raw'], 4)[0] == items.get(r['cnid'], 0), r['name']
            assert not r['raw'][3] & 0x10 or struct.unpack_from('>I', r['raw'], 84)[0] == folders.get(r['cnid'], 0), r['name']
            continue
        for at, kind in ((88, 0), (168, 0xFF)):
            for a, n in hfs.Fork(vol, r['raw'][at:at + 80], r['cnid'], kind).extents:
                assert not any(owner[a:a + n]), r['name']
                owner[a:a + n] = b'\1' * n
    bits = vol.alloc.read()
    assert all(bits[b >> 3] >> (7 - (b & 7)) & 1 for b in range(vol.total_blocks) if owner[b])
    free = sum(1 for b in range(vol.total_blocks) if not bits[b >> 3] >> (7 - (b & 7)) & 1)
    return dict(records=records, free_in_bitmap=free, free_in_header=vol.free_blocks, nodes_free=t.free)
