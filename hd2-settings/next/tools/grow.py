"""grow.py   hfs_add.Changes that can also put a file into new blocks when it outgrows its old ones.

    c = Grow(f)      c.put('/usr/x', data)      the same blocks while the new contents fit, else new ones
    c.finish(); check(c, c.plan()); c.commit(f_writable)

The old blocks are not written and are given back only in finish(), after every new block was taken: so they still hold the
old contents, and undoing the catalog, the bitmap and the volume header brings the old file back. That holds until
something else is written to the card, like every undo of ours."""
import os
import struct
import sys

sys.path[:0] = [p for p in (os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))) + r'\music',) if p not in sys.path]
import hfs_add  # noqa: E402
from hfs_add import Refused, units  # noqa: E402


class Grow(hfs_add.Changes):
    def __init__(self, f):
        super().__init__(f)
        self.moved, self.released = {}, []

    def put(self, path, data):
        rec = self.v.lookup(path)
        fork = self.v.data_fork(rec)
        if len(data) <= fork.blocks * self.bs:
            return self.replace(path, data)
        old = [struct.unpack_from('>II', rec['raw'], 104 + 8 * i) for i in range(8)]
        old = [e for e in old if e[1]]
        if path in self.moved or path in self.replaced or old != list(fork.extents) or sum(n for _s, n in old) != fork.blocks:
            raise Refused(path + ': its blocks are not all in the catalog, or it was changed already')
        need = -(-len(data) // self.bs)
        if self.free < need:
            raise Refused('no room for ' + path)
        new, at = self.take(need), 0
        for start, n in new:
            self.fresh.append((start * self.bs, data[at:at + n * self.bs].ljust(n * self.bs, b'\0')))
            at += n * self.bs
        self.field(48, -need)
        self.added_blocks += need
        self.released += old
        self.moved[path] = data
        listed = b''.join(struct.pack('>II', *e) for e in new).ljust(64, b'\0')

        def fork_of(d):
            struct.pack_into('>Q', d, 88, len(data))
            struct.pack_into('>I', d, 100, need)
            d[104:168] = listed
        self.tree.change((rec['parent'], units(rec['name'])), fork_of)
        return True

    def finish(self):
        for start, n in self.released:
            for b in range(start, start + n):
                assert self.bits[b >> 3] & 0x80 >> (b & 7)
                self.bits[b >> 3] &= ~(0x80 >> (b & 7)) & 255
            self.field(48, n)
        super().finish()


def used(bits, b):
    return bits[b >> 3] >> (7 - (b & 7)) & 1


def check(c, v):
    """hfs_add.check for a Grow: the volume v is the old one of c plus exactly what c did"""
    n = hfs_add.tree_check(v)
    old, new = c.v.records(), v.records()
    changed = {(r['parent'], r['name']) for r in (c.look(p) for p in [*c.replaced, *c.moved])}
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
    for p, data in [*c.replaced.items(), *c.moved.items()]:
        assert v.read_file(p) == data, p
    for p in c.moved:                                      # nothing but size, block count and places may differ
        a, b = c.v.lookup(p)['raw'], v.lookup(p)['raw']
        assert len(a) == len(b) and a[:88] == b[:88] and a[96:100] == b[96:100] and a[168:] == b[168:], p
    files_with_new = [p for p, r in c.made.items() if r['type'] == 2] + list(c.moved)
    owned = [b for p in files_with_new for a, cnt in v.data_fork(v.lookup(p)).extents for b in range(a, a + cnt)]
    given = [b for a, cnt in c.released for b in range(a, a + cnt)]
    bits = v.alloc.read()
    assert len(owned) == len(set(owned)) == c.added_blocks and len(given) == len(set(given)) and not set(owned) & set(given)
    assert all(not used(c.old_bits, b) and used(bits, b) for b in owned) and all(used(c.old_bits, b) and not used(bits, b) for b in given)
    want = bytearray(c.old_bits)
    for b in owned:
        want[b >> 3] |= 0x80 >> (b & 7)
    for b in given:
        want[b >> 3] &= ~(0x80 >> (b & 7)) & 255
    assert bytes(want) == bytes(bits)
    kept = [(at, at + len(b)) for at, b in c.fresh + c.writes]
    assert not [1 for b in given for lo, hi in kept if lo < (b + 1) * c.bs and hi > b * c.bs], 'an old block would be written'
    for p in {p.rsplit('/', 1)[0] for p in c.made} | {p for p, r in c.made.items() if r['type'] == 1}:
        inside = v.listdir(p)
        raw = v.lookup(p)['raw']
        assert struct.unpack_from('>I', raw, 4)[0] == len(inside), p
        assert not raw[3] & 0x10 or struct.unpack_from('>I', raw, 84)[0] == sum(r['type'] == 1 for r in inside), p
    assert v.free_blocks == c.v.free_blocks - c.added_blocks + len(given)
    assert hfs_add.bitmap_free(v) - v.free_blocks == hfs_add.bitmap_free(c.v) - c.v.free_blocks
    files, folders = struct.unpack_from('>II', v.header, 32)
    was = struct.unpack_from('>II', c.v.header, 32)
    assert files - was[0] == sum(r['type'] == 2 for r in c.made.values()) and folders - was[1] == sum(r['type'] == 1 for r in c.made.values())
    assert max(r['cnid'] for r in new.values()) < struct.unpack_from('>I', v.header, 64)[0]
    return n
