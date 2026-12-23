#!/usr/bin/env python3
"""Plan the move of launchd plists from /System/Library/LaunchDaemons.disabled
to /System/Library/LaunchDaemons as a byte delta. The image is only READ.

    bt_enable_daemons.py [--check-only] ROOTFS.HFS OUT.json [name.plist ...]

--check-only plans and self-checks without hashing the image or writing OUT.

Default names: com.apple.BlueTool.plist com.apple.BTServer.plist
The delta has the format of source/xnu-hd2/tools/leo-rootfs/claude-run36
(apply_delta_file.py ROOTFS.HFS OUT.json applies it and checks every old byte
and both whole-image hashes). To undo, swap old/new and the two hashes.

What a move is in HFS+ (no file data, no allocation, no volume header change):
  1. the file's catalog record leaves its leaf node and enters the leaf where
     the key (new parent CNID, name) sorts;
  2. the file's thread record gets the new parent CNID;
  3. the valence of both folders changes.
This tool only does the cases that need no B-tree restructuring and stops with
a message otherwise:
  - binary key order (HFSX, keyCompareType 0xBC);
  - the record is not the first one of its leaf, so no index key changes;
  - the destination leaf has room and the record does not become its first one
    (when the key sorts before a leaf's first record it is appended to the
    previous leaf, which is the same place in key order).
"""
import hashlib
import json
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..', 'wifi-panel', 'tools'))
import hfs  # noqa: E402

SRC = '/System/Library/LaunchDaemons.disabled'
DST = '/System/Library/LaunchDaemons'


class Node:
    def __init__(self, number, raw, size):
        self.number, self.size = number, size
        self.raw = bytearray(raw)

    @property
    def count(self):
        return struct.unpack_from('>H', self.raw, 10)[0]

    def offsets(self):
        return [struct.unpack_from('>H', self.raw, self.size - 2 * (i + 1))[0] for i in range(self.count + 1)]

    def key(self, i):
        o = self.offsets()[i]
        _kl, parent, nl = struct.unpack_from('>HIH', self.raw, o)
        return parent, tuple(struct.unpack_from('>%dH' % nl, self.raw, o + 8))

    def record(self, i):
        offs = self.offsets()
        return bytes(self.raw[offs[i]:offs[i + 1]])

    def free(self):
        return self.size - self.offsets()[-1] - 2 * (self.count + 1)

    def rebuild(self, records):
        """Same node descriptor, new record list."""
        body = b''.join(records)
        table = 2 * (len(records) + 1)
        if 14 + len(body) + table > self.size:
            raise SystemExit('node %d: no room' % self.number)
        new = bytearray(self.size)
        new[:14] = self.raw[:14]
        struct.pack_into('>H', new, 10, len(records))
        new[14:14 + len(body)] = body
        pos = 14
        for i, r in enumerate(records):
            struct.pack_into('>H', new, self.size - 2 * (i + 1), pos)
            pos += len(r)
        struct.pack_into('>H', new, self.size - 2 * (len(records) + 1), pos)
        self.raw = new


class Overlay:
    """The image with the patches laid over it, for reading only."""

    def __init__(self, path, patches):
        self.f, self.pos = open(path, 'rb'), 0
        self.patches = sorted((o, new) for o, (_old, new) in patches.items())

    def seek(self, pos, whence=0):
        self.pos = pos if whence == 0 else self.pos + pos
        return self.pos

    def read(self, n):
        self.f.seek(self.pos)
        data = bytearray(self.f.read(n))
        for o, new in self.patches:
            lo, hi = max(o, self.pos), min(o + len(new), self.pos + len(data))
            if lo < hi:
                data[lo - self.pos:hi - self.pos] = new[lo - o:hi - o]
        self.pos += len(data)
        return bytes(data)


def main(argv):
    check_only = '--check-only' in argv
    argv = [a for a in argv if a != '--check-only']
    if len(argv) < 3:
        raise SystemExit(__doc__)
    image, out = argv[1], argv[2]
    src_valence = dst_valence = -1
    names = argv[3:] or ['com.apple.BlueTool.plist', 'com.apple.BTServer.plist']
    vol = hfs.Volume(image)
    journaled, clean = vol.journal()
    if journaled and not clean:
        raise SystemExit('journal is not clean')
    header = vol.catalog.read(0, 512)
    size = struct.unpack_from('>H', header, 14 + 18)[0]
    if vol.sig != b'HX' or header[14 + 37] != 0xBC:
        raise SystemExit('catalog keys are not binary-compared (HFSX 0xBC): not handled')
    if size % vol.bs and vol.bs % size:
        raise SystemExit('catalog node size and allocation block size do not nest')

    nodes, order = {}, []
    number = struct.unpack_from('>I', header, 14 + 10)[0]
    while number:
        raw = vol.catalog.read(number * size, size)
        if raw[8] != 0xFF:
            raise SystemExit('node %d is not a leaf' % number)
        nodes[number] = Node(number, raw, size)
        order.append(number)
        number = struct.unpack_from('>I', raw, 0)[0]
    original = {n: bytes(nodes[n].raw) for n in order}

    src, dst = vol.lookup(SRC), vol.lookup(DST)
    if not src or not dst or src['type'] != 1 or dst['type'] != 1:
        raise SystemExit('folders not found')
    moved = 0
    for name in names:
        units = tuple(struct.unpack('>%dH' % len(name), name.encode('utf-16-be')))
        old_key, new_key = (src['cnid'], units), (dst['cnid'], units)
        rec = vol.records().get((src['cnid'], name))
        if (dst['cnid'], name) in vol.records():
            print('already enabled:', name)
            continue
        if not rec or rec['type'] != 2:
            raise SystemExit('%s/%s is not a file' % (SRC, name))
        # 1a. take the record out of its leaf
        for n in order:
            node = nodes[n]
            keys = [node.key(i) for i in range(node.count)]
            if old_key in keys:
                i = keys.index(old_key)
                if i == 0 or node.count < 2:
                    raise SystemExit('%s is the first record of leaf %d: index change needed, not handled' % (name, n))
                records = [node.record(k) for k in range(node.count)]
                record = bytearray(records.pop(i))
                node.rebuild(records)
                break
        else:
            raise SystemExit('record of %s not found in the leaves' % name)
        struct.pack_into('>I', record, 2, dst['cnid'])
        # 1b. put it where the new key sorts
        target = None
        for at, n in enumerate(order):
            node = nodes[n]
            keys = [node.key(i) for i in range(node.count)]
            if keys and keys[-1] < new_key and at + 1 < len(order):
                continue
            position = sum(1 for k in keys if k < new_key)
            if position == 0:
                if at == 0:
                    raise SystemExit('key sorts before the whole tree')
                node = nodes[order[at - 1]]
                position = node.count
            target = (node, position)
            break
        node, position = target
        where = node.number
        if node.free() < len(record) + 2:
            raise SystemExit('leaf %d has no room for %s (%d free): split needed, not handled'
                             % (node.number, name, node.free()))
        records = [node.record(k) for k in range(node.count)]
        records.insert(position, bytes(record))
        node.rebuild(records)
        # 2. thread record: (file CNID, "") -> type 4, reserved, parent CNID, name
        for n in order:
            node = nodes[n]
            keys = [node.key(i) for i in range(node.count)]
            if (rec['cnid'], ()) in keys:
                o = node.offsets()[keys.index((rec['cnid'], ()))]
                kl = struct.unpack_from('>H', node.raw, o)[0]
                p = o + ((kl + 3) & ~1)
                kind, _reserved, parent = struct.unpack_from('>HHI', node.raw, p)
                if kind != 4 or parent != src['cnid']:
                    raise SystemExit('unexpected thread record for %s' % name)
                struct.pack_into('>I', node.raw, p + 4, dst['cnid'])
                break
        else:
            raise SystemExit('thread record of %s not found' % name)
        moved += 1
        print('move %s (CNID %d): leaf record -> leaf %d position %d' % (name, rec['cnid'], where, position))
    if not moved:
        raise SystemExit('nothing to do')
    # 3. folder valence (folder record: type, flags, valence)
    for folder, change in ((src, -moved), (dst, moved)):
        key = (folder['parent'], tuple(struct.unpack('>%dH' % len(folder['name']), folder['name'].encode('utf-16-be'))))
        for n in order:
            node = nodes[n]
            keys = [node.key(i) for i in range(node.count)]
            if key in keys:
                o = node.offsets()[keys.index(key)]
                kl = struct.unpack_from('>H', node.raw, o)[0]
                p = o + ((kl + 3) & ~1)
                kind, _flags, valence = struct.unpack_from('>HHI', node.raw, p)
                if kind != 1 or valence + change < 0:
                    raise SystemExit('unexpected folder record')
                struct.pack_into('>I', node.raw, p + 4, valence + change)
                if folder is src:
                    src_valence = valence + change
                else:
                    dst_valence = valence + change
                print('valence of %s: %d -> %d' % (folder['name'], valence, valence + change))
                break
        else:
            raise SystemExit('folder record not found')

    # the tree must still be in key order, with every first key unchanged
    last = None
    for n in order:
        node = nodes[n]
        if node.key(0) != Node(n, original[n], size).key(0):
            raise SystemExit('first key of leaf %d changed' % n)
        for i in range(node.count):
            k = node.key(i)
            if last is not None and not last < k:
                raise SystemExit('key order broken in leaf %d' % n)
            last = k

    patches = {}
    for n in order:
        new, old = bytes(nodes[n].raw), original[n]
        if new == old:
            continue
        base = vol.catalog_image_offset(n * size)
        i = 0
        while i < size:
            if new[i] != old[i]:
                j = i
                while j < size and new[j:j + 4] != old[j:j + 4]:
                    j += 1
                patches[base + i] = (old[i:j], new[i:j])
                i = j
            else:
                i += 1
    # read the patched image back through the same HFS reader
    check = hfs.Volume(Overlay(image, patches))
    enabled = [r['name'] for r in check.listdir(DST)]
    disabled = [r['name'] for r in check.listdir(SRC)]
    for name in names:
        if name not in enabled or name in disabled:
            raise SystemExit('self-check: %s is not where it should be' % name)
        if check.read_file(DST + '/' + name) != vol.read_file(SRC + '/' + name):
            raise SystemExit('self-check: %s content differs' % name)
    if len(enabled) != dst_valence or len(disabled) != src_valence:
        raise SystemExit('self-check: folder valence does not match the listing')
    print('self-check passed: %d plists enabled, %d disabled' % (len(enabled), len(disabled)))
    if check_only:
        return
    total = os.path.getsize(image)
    before, after = hashlib.sha256(), hashlib.sha256()
    with open(image, 'rb') as f:
        pos = 0
        while True:
            chunk = f.read(1 << 22)
            if not chunk:
                break
            before.update(chunk)
            hit = [o for o in patches if pos <= o < pos + len(chunk)]
            if hit:
                chunk = bytearray(chunk)
                for o in hit:
                    old, new = patches[o]
                    if o - pos + len(old) > len(chunk) or bytes(chunk[o - pos:o - pos + len(old)]) != old:
                        raise SystemExit('patch at %d does not match the image' % o)
                    chunk[o - pos:o - pos + len(new)] = new
            after.update(chunk)
            pos += len(chunk)
    delta = {
        'input_sha256': before.hexdigest(), 'output_sha256': after.hexdigest(), 'bytes': total,
        'patches': [{'offset': o, 'old': patches[o][0].hex(), 'new': patches[o][1].hex()} for o in sorted(patches)],
        'scope': 'move %s from LaunchDaemons.disabled to LaunchDaemons (catalog records, thread records, '
                 'folder valence; no file data, no allocation change)' % ', '.join(names),
        'signature': 'no binary or signature change',
    }
    with open(out, 'w') as f:
        f.write(json.dumps(delta, indent=1) + '\n')
    print(len(delta['patches']), 'runs,', sum(len(p['new']) // 2 for p in delta['patches']), 'bytes ->', out)
    print('input ', delta['input_sha256'])
    print('output', delta['output_sha256'])


if __name__ == '__main__':
    main(sys.argv)
