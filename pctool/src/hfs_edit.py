"""Adds, replaces and deletes files, folders and links in an HFSX volume without mounting it. Nothing is written here: a Changes object
collects the writes in memory, plan() is a volume with them laid over it, check() compares that volume with the old one, card.py writes.

The three B-trees (catalog, extents overflow, attributes) are changed for real: a full node is split, an empty one is freed, index
nodes, node map and counts follow. New entries get new catalog IDs.

    c = Changes(f)                          f = the image, or a store.View
    c.folder(path)  c.file(path, data)  c.link(path, to)  c.delete(path)  c.delete_tree(path)
    c.finish(); check(c, c.plan())
Paths are real ones: /private/var, not /var.
"""
import bisect
import os
import struct
import time
import unicodedata

import hfs

HARD = b'hlnkhfs+'
PRIVATE = '\0\0\0\0HFS+ Private Data'


class Overlay:
    """the image with the planned writes laid over it, only for reading"""

    def __init__(self, f, writes):
        self.f, self.pos = f, 0
        self.writes = sorted((w for w in writes if w[1]), key=lambda w: w[0])
        self.starts = [w[0] for w in self.writes]
        for (a, x), (b, _y) in zip(self.writes, self.writes[1:]):
            assert a + len(x) <= b, 'two writes to the same place'

    def seek(self, pos):
        self.pos = pos

    def read(self, n):
        self.f.seek(self.pos)
        out = bytearray(self.f.read(n))
        i = max(bisect.bisect_right(self.starts, self.pos) - 1, 0)
        end = self.pos + len(out)
        while i < len(self.writes) and self.starts[i] < end:
            at, new = self.writes[i]
            a, b = max(at, self.pos), min(at + len(new), end)
            if a < b:
                out[a - self.pos:b - self.pos] = new[a - at:b - at]
            i += 1
        self.pos = end
        return bytes(out)


class Refused(Exception):
    pass


def units(name):
    b = name.encode('utf-16-be')
    return struct.unpack('>%dH' % (len(b) // 2), b)


def decomposed(name):
    """as HFS+ stores it (some ranges stay composed)"""
    def stays(ch):
        o = ord(ch)
        return 0x2000 <= o <= 0x2FFF or 0xF900 <= o <= 0xFAFF or 0x2F800 <= o <= 0x2FAFF
    if any(stays(c) for c in name):
        return ''.join(c if stays(c) else unicodedata.normalize('NFD', c) for c in name)
    return unicodedata.normalize('NFD', name)


def hfs_name(name, limit=100):
    """a name from the PC: decomposed, no path separators, not hidden, not too long"""
    out = decomposed(name).replace('/', '_').replace(':', '_').lstrip('.')
    stem, ext = os.path.splitext(out)
    while len(units(stem + ext)) > limit:
        stem = stem[:-1]
    return stem.rstrip() + ext


# ---- keys: catalog (parent, name), extents (file, fork, first block), attributes (file, name, 0) ----

def key_of(rec):
    _kl, parent, n = struct.unpack_from('>HIH', rec)
    return parent, struct.unpack_from('>%dH' % n, rec, 8)


def key_bytes(parent, name=''):
    u = units(name)
    return struct.pack('>HIH', 6 + 2 * len(u), parent, len(u)) + struct.pack('>%dH' % len(u), *u)


def extent_key(rec):
    _kl, kind, _pad, cnid, start = struct.unpack_from('>HBBII', rec)
    return cnid, kind, start


def note_key(rec):
    _kl, _pad, cnid, start, n = struct.unpack_from('>HHIIH', rec)
    return cnid, struct.unpack_from('>%dH' % n, rec, 14), start


class Tree:
    """one B-tree, nodes read when needed"""

    def __init__(self, vol, fork=None, key=key_of):
        self.v, self.fork, self.key = vol, fork or vol.catalog, key
        head = self.fork.read(0, 512)
        self.size = struct.unpack_from('>H', head, 32)[0]
        self.header = bytearray(self.fork.read(0, self.size))
        self.nodes, self.dirty = {}, set()
        if self.header[8] != 1 or key is key_of and (self.header[51] != 0xBC or not self.get('>I', 52) & 4):
            raise Refused('not an HFSX catalog with variable index keys')
        o = struct.unpack_from('>4H', self.header, self.size - 8)          # record offsets, last one first: free, map, user, header
        self.map_at, self.map_end = o[1], o[0]
        if self.get('>I', 36) > (self.map_end - self.map_at) * 8 and struct.unpack_from('>I', self.header)[0] == 0:
            raise Refused('the node map is too short')
        self.free_from = 0

    def get(self, fmt, at):
        return struct.unpack_from(fmt, self.header, at)[0]

    def add(self, fmt, at, n):
        struct.pack_into(fmt, self.header, at, self.get(fmt, at) + n)

    def node(self, n):
        """[fLink, bLink, kind, height, [records]]"""
        if n not in self.nodes:
            raw = self.fork.read(n * self.size, self.size)
            f, b, kind, height, count = struct.unpack_from('>IIBBH', raw)
            at = [struct.unpack_from('>H', raw, self.size - 2 * (i + 1))[0] for i in range(count + 1)]
            self.nodes[n] = [f, b, kind, height, [raw[at[i]:at[i + 1]] for i in range(count)]]
        return self.nodes[n]

    def room(self, recs):
        return self.size - 14 - sum(map(len, recs)) - 2 * (len(recs) + 1)

    def raw(self, n):
        if self.nodes[n] is None:
            return bytes(self.size)
        f, b, kind, height, recs = self.nodes[n]
        out = bytearray(struct.pack('>IIBBHH', f, b, kind, height, len(recs), 0) + b''.join(recs)).ljust(self.size, b'\0')
        pos = 14
        for i in range(len(recs) + 1):
            struct.pack_into('>H', out, self.size - 2 * (i + 1), pos)
            pos += len(recs[i]) if i < len(recs) else 0
        return bytes(out)

    def new_node(self, kind, height, recs):
        for n in range(self.free_from, min(self.get('>I', 36), (self.map_end - self.map_at) * 8)):
            at, bit = self.map_at + (n >> 3), 0x80 >> (n & 7)
            if not self.header[at] & bit:
                self.header[at] |= bit
                self.add('>I', 40, -1)
                self.nodes[n] = [0, 0, kind, height, recs]
                self.dirty.add(n)
                self.free_from = n + 1
                return n
        raise Refused('no free node')

    def down(self, r):
        return struct.unpack_from('>I', r, 2 + struct.unpack_from('>H', r)[0])[0]

    def find(self, key):
        """(leaf, position of the last record <= key, way down); position -1 when the key is before all of them"""
        n, way = self.get('>I', 16), []
        if not n:
            return 0, -1, way
        while True:
            node = self.node(n)
            i = -1
            for i, r in enumerate(node[4]):
                if self.key(r) > key:
                    i -= 1
                    break
            if node[2] == 0xFF:
                return n, i, way
            i = max(i, 0)
            way.append((n, i))
            n = self.down(node[4][i])

    def lookup(self, key):
        n, i, _way = self.find(key)
        if i >= 0 and self.key(self.node(n)[4][i]) == key:
            return self.node(n)[4][i]
        return None

    def insert(self, rec):
        key = self.key(rec)
        n, i, way = self.find(key)
        if not n:                                                           # an empty tree
            n = self.new_node(0xFF, 1, [rec])
            struct.pack_into('>HI', self.header, 14, 1, n)
            struct.pack_into('>II', self.header, 24, n, n)
        else:
            if i >= 0 and self.key(self.node(n)[4][i]) == key:
                raise Refused('the name is there already')
            self.put(n, i + 1, rec, way)
            if i < 0:                                                       # a new first key of the whole tree
                self.first_key(self.node(n))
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

    def delete(self, key):
        n, i, way = self.find(key)
        if i < 0 or self.key(self.node(n)[4][i]) != key:
            raise Refused('no such record')
        self.add('>I', 20, -1)
        self.drop(n, i, way)
        while True:                                                         # a root with one child is not needed
            root = self.get('>I', 16)
            node = root and self.node(root)
            if not root or node[2] != 0 or len(node[4]) != 1:
                return
            struct.pack_into('>HI', self.header, 14, node[3] - 1, self.down(node[4][0]))
            self.release(root)

    def drop(self, n, i, way):
        """takes record i out of node n; an empty node goes out of the chain and out of the node above"""
        node = self.node(n)
        node[4] = node[4][:i] + node[4][i + 1:]
        self.dirty.add(n)
        if node[4]:
            if i == 0 and way:
                self.first_key(node)
            return
        after, before = node[0], node[1]
        if before:
            self.node(before)[0] = after
            self.dirty.add(before)
        if after:
            self.node(after)[1] = before
            self.dirty.add(after)
        if node[2] == 0xFF:
            if self.get('>I', 24) == n:
                struct.pack_into('>I', self.header, 24, after)
            if self.get('>I', 28) == n:
                struct.pack_into('>I', self.header, 28, before)
        self.release(n)
        if way:
            self.drop(way[-1][0], way[-1][1], way[:-1])
        elif self.key is key_of:
            raise Refused('the catalog would be empty')
        else:
            struct.pack_into('>HI', self.header, 14, 0, 0)

    def release(self, n):
        at, bit = self.map_at + (n >> 3), 0x80 >> (n & 7)
        assert self.header[at] & bit
        self.header[at] &= ~bit & 0xFF
        self.add('>I', 40, 1)
        self.nodes[n] = None                                                # written as zeros
        self.dirty.add(n)
        self.free_from = min(self.free_from, n)

    def first_key(self, node):
        """the first key of this node changed: the nodes above it follow, from the top down. The new key may be longer, so that a node is split"""
        low = node[4][0][:2 + struct.unpack_from('>H', node[4][0])[0]]
        key, height = self.key(low), node[3]
        way = self.find(key)[2]
        levels = []
        for n, at in reversed([w for w in way if self.node(w[0])[3] > height]):
            levels.append(self.node(n)[3])
            if at:
                break
        for level in reversed(levels):
            way = self.find(key)[2]
            k = next(k for k, w in enumerate(way) if self.node(w[0])[3] == level)
            n, at = way[k]
            up = self.node(n)
            child = up[4][at][2 + struct.unpack_from('>H', up[4][at])[0]:]
            if self.key(up[4][at]) != key:
                up[4] = up[4][:at] + up[4][at + 1:]
                self.put(n, at, bytes(low) + bytes(child), way[:k])

    def change(self, key, patch):
        """patch(bytearray of the record data) on an existing record, same length"""
        n, i, _way = self.find(key)
        rec = bytearray(self.node(n)[4][i])
        assert self.key(rec) == key
        o = 2 + struct.unpack_from('>H', rec)[0]
        data = rec[o:]
        patch(data)
        assert len(data) == len(rec) - o
        self.node(n)[4][i] = bytes(rec[:o] + data)
        self.dirty.add(n)

    def writes(self):
        out = []

        def place(pos):
            for a, n in self.fork.extents:
                if pos < n * self.v.bs:
                    return a * self.v.bs + pos
                pos -= n * self.v.bs
            raise AssertionError
        step = min(self.size, self.v.bs)                                    # a node may be larger than a block, and lie in two pieces
        for n, raw in [(n, self.raw(n)) for n in sorted(self.dirty)] + [(0, bytes(self.header))]:
            if raw != self.fork.read(n * self.size, self.size):
                out += [(place(n * self.size + k), raw[k:k + step]) for k in range(0, self.size, step)]
        return out


def attribute_fork(v):
    f = hfs.Fork(v, v.header[352:432], 8, 0)
    return f if f.size else None


def notes_of(v, cnids):
    """{cnid: [(name, bytes or None when it lies outside the tree)]}: what iOS keeps at the files (extended attributes)"""
    out, fork = {}, attribute_fork(v)
    if fork:
        for _pos, b, off in v._leaves(fork):
            kl, _pad, cnid, _start, n = struct.unpack_from('>HHIIH', b, off)
            if cnid in cnids:
                name, p = b[off + 14:off + 14 + 2 * n].decode('utf-16-be'), off + 2 + kl
                kind, size = struct.unpack_from('>I8xI', b, p)
                out.setdefault(cnid, []).append((name, bytes(b[p + 16:p + 16 + size]) if kind == 0x10 else None))
    return out


def real_file(v, rec):
    """a hard link leads to the file with the contents (every picture that iOS saves is one)"""
    if rec['type'] == 2 and rec['raw'][48:56] == HARD:
        number = struct.unpack_from('>I', rec['raw'], 44)[0]
        folder = v.records().get((2, PRIVATE))
        rec = folder and v.records().get((folder['cnid'], 'iNode%d' % number))
        if not rec:
            raise FileNotFoundError('iNode%d' % number)
    return rec


class Changes:
    def __init__(self, f):
        self.f = f
        self.v = hfs.Volume(f)
        journaled, clean = self.v.journal()
        if self.v.sig != b'HX' or not clean or journaled and not getattr(f, 'replays', False):
            raise Refused('not the expected kind of volume')
        self.bs, self.tree = self.v.bs, Tree(self.v)
        self.extra = Tree(self.v, self.v.extfork, extent_key)
        fork = attribute_fork(self.v)
        self.notes = fork and Tree(self.v, fork, note_key)
        self.old_bits = self.v.alloc.read()
        self.bits, self.vh = bytearray(self.old_bits), bytearray(self.v.header)
        self.fresh, self.writes = [], []            # into blocks that were free; everything else
        self.made, self.gone, self.added_blocks = {}, {}, 0
        self.runs = None                            # [[first free block, blocks]]
        self.now = int(time.time()) + 2082844800
        self.children = None

    def field(self, at, n):
        struct.pack_into('>I', self.vh, at, struct.unpack_from('>I', self.vh, at)[0] + n)

    @property
    def free(self):
        return struct.unpack_from('>I', self.vh, 48)[0]

    def look(self, path):
        path = path.rstrip('/')
        if path in self.made:
            return self.made[path]
        if path in self.gone:
            return None
        try:
            r = self.v.lookup(path)
        except (FileNotFoundError, NotADirectoryError):
            return None
        return dict(cnid=r['cnid'], type=r['type'], parent=r['parent'], name=r['name'])

    def _entry(self, path, folder, uid, gid, mode, forks=b'', finder=bytes(16)):
        above, name = path.rsplit('/', 1)
        up = self.look(above) if above else dict(type=1, cnid=2, **dict(zip(('parent', 'name'), next(k for k, r in self.v.records().items() if r['cnid'] == 2))))
        if not up or up['type'] != 1:
            raise Refused('no folder ' + above)
        cnid = struct.unpack_from('>I', self.vh, 64)[0]
        self.field(64, 1)
        self.field(36 if folder else 32, 1)
        head = struct.pack('>HHII5I', 1 if folder else 2, 0x10 if folder else 2, 0, cnid, *([self.now] * 4), 0)
        head += struct.pack('>IIBBHI', uid, gid, 0, 0, (0o40000 if folder else 0) | mode, 0 if folder else 1) + (bytes(16) if folder else finder)
        head = head.ljust(88, b'\0')
        n = len(units(name))
        self.tree.insert(key_bytes(up['cnid'], name) + head + forks)
        self.tree.insert(key_bytes(cnid) + struct.pack('>HHIH', 3 if folder else 4, 0, up['cnid'], n) + key_bytes(0, name)[8:])
        self._parent(up, 1, folder)
        self.made[path] = dict(cnid=cnid, type=1 if folder else 2, parent=up['cnid'], name=name)
        return cnid

    def _parent(self, up, n, folder):
        def bump(d):
            assert struct.unpack_from('>I', d, 8)[0] == up['cnid']
            struct.pack_into('>I', d, 4, struct.unpack_from('>I', d, 4)[0] + n)
            struct.pack_into('>II', d, 16, self.now, self.now)
            if folder and struct.unpack_from('>H', d, 2)[0] & 0x10:
                struct.pack_into('>I', d, 84, struct.unpack_from('>I', d, 84)[0] + n)
        self.tree.change((up['parent'], units(up['name'])), bump)

    def folder(self, path, uid=0, gid=0, mode=0o755):
        r = self.look(path)
        if r:
            if r['type'] != 1:
                raise Refused(path + ' is a file')
            return
        self._entry(path, True, uid, gid, mode)

    def take(self, need):
        """[(start, blocks)], one piece if possible, else the largest ones"""
        if self.runs is None:
            text = ''.join('{:08b}'.format(b) for b in self.bits)[:self.v.total_blocks]
            self.runs, at = [], text.find('0')
            while at >= 0:
                end = text.find('1', at)
                end = len(text) if end < 0 else end
                self.runs.append([at, end - at])
                at = text.find('0', end)
        if sum(r[1] for r in self.runs) < need:
            raise Refused('no room for %d blocks' % need)
        out = []
        whole = next((r for r in self.runs if r[1] >= need), None)
        for r in [whole] if whole else sorted(self.runs, key=lambda r: -r[1]):
            k = min(need, r[1])
            out.append((r[0], k))
            r[0], r[1], need = r[0] + k, r[1] - k, need - k
            if not need:
                break
        self.runs = [r for r in self.runs if r[1]]
        for start, n in out:
            for b in range(start, start + n):
                assert not self.bits[b >> 3] & 0x80 >> (b & 7)
                self.bits[b >> 3] |= 0x80 >> (b & 7)
        return out

    def file(self, path, data, uid=0, gid=0, mode=0o644, finder=bytes(16)):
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

        def eight(part):
            return b''.join(struct.pack('>II', *e) for e in part).ljust(64, b'\0')
        fork = struct.pack('>QII', len(data), 0, need) + eight(ext[:8])
        cnid = self._entry(path, False, uid, gid, mode if mode & 0o170000 else 0o100000 | mode, fork + bytes(80), finder)
        done = sum(n for _s, n in ext[:8])
        for k in range(8, len(ext), 8):
            self.extra.insert(struct.pack('>HBBII', 10, 0, 0, cnid, done) + eight(ext[k:k + 8]))
            done += sum(n for _s, n in ext[k:k + 8])
        self.made[path]['data'] = data

    def link(self, path, to, uid=0, gid=0):
        self.file(path, to.encode(), uid, gid, 0o120755, b'slnkrhap' + bytes(8))

    def inside(self, path):
        """names in a folder, as it is now"""
        r = self.look(path)
        if self.children is None:
            self.children = {}
            for parent, name in self.v.records():
                self.children.setdefault(parent, []).append(name)
        old = [n for n in self.children.get(r['cnid'], ()) if path + '/' + n not in self.gone]
        return old + [p[len(path) + 1:] for p in self.made if p.rsplit('/', 1)[0] == path and p[len(path) + 1:] not in old]

    def delete(self, path):
        """one file, link or empty folder of the old volume: its records, blocks, extended attributes, counts"""
        if path in self.made or path in self.gone:
            raise Refused('not from the card: ' + path)
        r = self.v.lookup(path)
        raw = r['raw']
        if r['type'] == 2 and raw[48:56] == HARD:
            raise Refused('a hard link: ' + path)
        if r['type'] == 1 and self.inside(path):
            raise Refused('not empty: ' + path)
        up, blocks = self.look(path.rsplit('/', 1)[0]), []
        for at, kind in ((88, 0), (168, 0xFF)) if r['type'] == 2 else ():
            ext = hfs.Fork(self.v, raw[at:at + 80], r['cnid'], kind).extents
            blocks += [b for s, n in ext for b in range(s, s + n)]
            done = sum(struct.unpack_from('>I', raw, at + 20 + 8 * i)[0] for i in range(8))
            while (rec := self.extra.lookup((r['cnid'], kind, done))) is not None:
                self.extra.delete((r['cnid'], kind, done))
                done += sum(struct.unpack_from('>I', rec, 16 + 8 * i)[0] for i in range(8))
        for b in blocks:
            if b >= self.v.total_blocks or not self.bits[b >> 3] & 0x80 >> (b & 7):
                raise Refused('the block map does not fit: ' + path)
            self.bits[b >> 3] &= ~(0x80 >> (b & 7)) & 0xFF
        if struct.unpack_from('>H', raw, 2)[0] & 0xC:                       # attributes or an access list
            for name, data in notes_of(self.v, {r['cnid']}).get(r['cnid'], ()):
                if data is None:
                    raise Refused('a large extended attribute: ' + path)
                self.notes.delete((r['cnid'], units(name), 0))
        self.tree.delete((r['parent'], units(r['name'])))
        threads = 0
        if self.tree.lookup((r['cnid'], ())) is not None:
            self.tree.delete((r['cnid'], ()))
            threads = 1
        self.field(32 if r['type'] == 2 else 36, -1)
        self.field(48, len(blocks))
        self._parent(up, -1, r['type'] == 1)
        self.gone[path] = dict(parent=r['parent'], name=r['name'], cnid=r['cnid'], type=r['type'], blocks=blocks, threads=threads)
        self.runs = None

    def delete_tree(self, path):
        r = self.look(path)
        if r['type'] == 1:
            for n in self.inside(path):
                self.delete_tree(path + '/' + n)
        self.delete(path)

    def put(self, path, data, uid=0, gid=0, mode=0o644):
        """a file with these contents, in the place of an old one if there is one; that one's owner and mode stay"""
        if self.look(path):
            p = self.v.perms(self.v.lookup(path))
            uid, gid, mode = p['uid'], p['gid'], p['mode']
            self.delete(path)
        self.file(path, data, uid, gid, mode)

    def finish(self):
        """bitmap, trees, header, in this order after the contents"""
        pos = 0
        for start, n in self.v.alloc.extents:
            for k in range(pos, pos + n * self.bs, 512):
                if self.old_bits[k:k + 512] != self.bits[k:k + 512]:
                    self.writes.append((start * self.bs + k - pos, bytes(self.bits[k:k + 512])))
            pos += n * self.bs
        for t in (self.extra, self.notes, self.tree):
            if t:
                self.writes += t.writes()
        if bytes(self.vh) != self.v.header:
            self.writes.append((1024, bytes(self.vh)))
            alt = self.v.total_blocks * self.bs - 1024
            self.f.seek(alt)
            if self.f.read(2) == self.v.sig:
                self.writes.append((alt, bytes(self.vh)))

    def plan(self):
        return hfs.Volume(Overlay(self.f, self.fresh + self.writes))


def tree_check(v, fork=None, key=key_of):
    """every node from the root down: order, links, first keys, node map, counts; returns the number of leaf records"""
    t = Tree(v, fork, key)
    seen, leaves, chains = {0}, 0, {}

    def down(n, height, low):
        nonlocal leaves
        assert n not in seen
        seen.add(n)
        node = t.node(n)
        assert node[3] == height and node[4] and t.room(node[4]) >= 0
        keys = [key(r) for r in node[4]]
        assert keys == sorted(set(keys)) and (low is None or keys[0] == low)
        chains.setdefault(height, []).append((n, node[0], node[1], keys[0], keys[-1]))
        if node[2] == 0xFF:
            assert height == 1
            leaves += len(keys)
            return
        assert node[2] == 0 and height > 1
        for r, k in zip(node[4], keys):
            down(t.down(r), height - 1, k)
    if t.get('>I', 16):
        down(t.get('>I', 16), t.get('>H', 14), None)
        assert (chains[1][0][0], chains[1][-1][0]) == (t.get('>I', 24), t.get('>I', 28))
    for c in chains.values():
        for a, b in zip([(0, c[0][0], 0, None, None)] + c, c + [(0, 0, c[-1][0], None, None)]):
            assert a[1] == b[0] and b[2] == a[0]
            assert a[4] is None or b[3] is None or a[4] < b[3]
    assert leaves == t.get('>I', 20)
    m = t.header[t.map_at:t.map_end]
    used = {n for n in range(min(t.get('>I', 36), len(m) * 8)) if m[n >> 3] >> (7 - (n & 7)) & 1}
    if not struct.unpack_from('>I', t.header)[0]:                           # else the map goes on in another node: only iOS changes such a tree
        assert seen == used and t.get('>I', 36) - len(used) == t.get('>I', 40), (len(seen), len(used))
    return leaves


def bitmap_free(v):
    m = v.alloc.read()
    return sum(8 - x.bit_count() for x in m[:v.total_blocks >> 3]) + sum(1 for q in range(v.total_blocks & ~7, v.total_blocks) if not m[q >> 3] >> (7 - (q & 7)) & 1)


def check(c, v):
    """the volume v is the old one of c plus exactly what c made, less exactly what c deleted, and every write lies where it may"""
    n = tree_check(v)
    tree_check(v, v.extfork, extent_key)
    if c.notes:
        assert tree_check(c.v, attribute_fork(c.v), note_key) >= tree_check(v, attribute_fork(v), note_key)
    old, new = c.v.records(), v.records()
    ours = {(r['parent'], r['name']) for r in c.made.values()}
    gone = {(r['parent'], r['name']) for r in c.gone.values()}
    changed = {r['parent'] for r in list(c.made.values()) + list(c.gone.values())}      # folders with new counts
    assert gone <= set(old) and ours & set(old) <= gone and set(new) == set(old) - gone | ours
    for k, r in old.items():
        if k in gone:
            continue
        a, b = r['raw'], new[k]['raw']
        assert a == b or r['cnid'] in changed and r['type'] == 1 and (a[:4], a[8:16], a[24:84]) == (b[:4], b[8:16], b[24:84]), k
    owned = []
    for p, r in c.made.items():
        rec = new[(r['parent'], r['name'])]
        assert rec['cnid'] == r['cnid']
        if r['type'] == 2:
            fork = v.data_fork(rec)
            assert fork.read() == r['data'], p
            owned += [b for a, cnt in fork.extents for b in range(a, a + cnt)]
    freed = [b for r in c.gone.values() for b in r['blocks']]
    assert len(owned) == len(set(owned)) == c.added_blocks and len(freed) == len(set(freed))
    want = bytearray(c.v.alloc.read())
    for b in freed:
        assert want[b >> 3] & 0x80 >> (b & 7)
        want[b >> 3] ^= 0x80 >> (b & 7)
    for b in owned:
        assert not want[b >> 3] & 0x80 >> (b & 7)
        want[b >> 3] ^= 0x80 >> (b & 7)
    assert bytes(want) == v.alloc.read()
    items, folders, by_id = {}, {}, {}
    for (parent, _name), r in new.items():
        items[parent] = items.get(parent, 0) + 1
        folders[parent] = folders.get(parent, 0) + (r['type'] == 1)
        by_id[r['cnid']] = r
    for cnid in changed | {r['cnid'] for r in c.made.values() if r['type'] == 1}:
        if cnid in by_id:
            raw = by_id[cnid]['raw']
            assert struct.unpack_from('>I', raw, 4)[0] == items.get(cnid, 0)
            assert not raw[3] & 0x10 or struct.unpack_from('>I', raw, 84)[0] == folders.get(cnid, 0)
    assert v.free_blocks == c.v.free_blocks - c.added_blocks + len(freed)
    assert bitmap_free(v) - v.free_blocks == bitmap_free(c.v) - c.v.free_blocks
    for at, kind in ((32, 2), (36, 1)):
        more = sum(r['type'] == kind for r in c.made.values()) - sum(r['type'] == kind for r in c.gone.values())
        assert struct.unpack_from('>I', v.header, at)[0] - struct.unpack_from('>I', c.v.header, at)[0] == more
    threads = sum(r['threads'] for r in c.gone.values())
    assert n - struct.unpack_from('>I', c.v.catalog.read(0, 512), 20)[0] == 2 * len(c.made) - len(gone) - threads
    assert max(by_id) < struct.unpack_from('>I', v.header, 64)[0]
    bs = v.bs
    forks = [c.v.alloc, c.v.catalog, c.v.extfork] + ([c.notes.fork] if c.notes else [])
    places = [(s * bs, (s + k) * bs) for f in forks for s, k in f.extents] + [(1024, 1536), (v.total_blocks * bs - 1024, v.total_blocks * bs - 512)]
    for at, data in c.writes:
        assert any(a <= at and at + len(data) <= b for a, b in places), at
    mine = set(owned)
    for at, data in c.fresh:
        assert at % bs == 0 and set(range(at // bs, (at + len(data) + bs - 1) // bs)) <= mine, at
    return n
