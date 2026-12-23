#!/usr/bin/env python3
"""Read-only HFS+/HFSX reader working in place on a raw image (no copy).

Used by the Wi-Fi panel tools to pull files out of ROOTFS.HFS and to report
where their bytes live (allocation-block extents -> absolute image offsets).
Handles extents-overflow records, so fragmented files (the dyld shared
cache) are read correctly.

CLI:
  hfs.py IMAGE info
  hfs.py IMAGE ls   /System/Library/PreferenceBundles/HD2WiFiSettings.bundle
  hfs.py IMAGE stat /path/to/file          (extents, offsets, slack, sha256)
  hfs.py IMAGE cat  /path/to/file OUTFILE
"""
import hashlib
import struct
import sys


class Fork:
    def __init__(self, vol, raw, cnid, forktype):
        self.vol = vol
        self.size, _clump, self.blocks = struct.unpack_from('>QII', raw, 0)
        ext = [struct.unpack_from('>II', raw, 16 + 8 * i) for i in range(8)]
        self.extents = [e for e in ext if e[1]]
        have = sum(n for _, n in self.extents)
        while have < self.blocks:                     # extents overflow file
            more = vol.overflow_extents(cnid, forktype, have)
            if not more:
                raise ValueError('missing overflow extents for cnid %d' % cnid)
            self.extents += more
            have += sum(n for _, n in more)

    def runs(self):
        """[(image_offset, bytes)] covering the logical size."""
        bs, left, out = self.vol.bs, self.size, []
        for a, n in self.extents:
            if left <= 0:
                break
            take = min(left, n * bs)
            out.append((a * bs, take))
            left -= take
        return out

    def read(self, pos=0, n=None):
        if n is None:
            n = self.size - pos
        n = max(0, min(n, self.size - pos))
        out, bs, f = bytearray(), self.vol.bs, self.vol.f
        for a, cnt in self.extents:
            length = cnt * bs
            if pos >= length:
                pos -= length
                continue
            take = min(n - len(out), length - pos)
            f.seek(a * bs + pos)
            out += f.read(take)
            pos = 0
            if len(out) >= n:
                break
        if len(out) != n:
            raise ValueError('short read')
        return bytes(out)


class Volume:
    def __init__(self, path, writable=False):
        # path may also be an already open file-like object (seek/read)
        self.f = path if hasattr(path, 'read') else open(path, 'r+b' if writable else 'rb')
        self.f.seek(1024)
        self.header = h = self.f.read(512)
        self.sig = h[:2]
        if self.sig not in (b'H+', b'HX'):
            raise ValueError('not an HFS+/HFSX volume')
        self.bs, self.total_blocks, self.free_blocks = struct.unpack_from('>III', h, 40)
        self._ovf = None
        self.alloc = Fork(self, h[112:192], 6, 0)
        self.extfork = Fork(self, h[192:272], 3, 0)
        self.catalog = Fork(self, h[272:352], 4, 0)
        self._records = None

    def journal(self):
        """(journaled, clean). A dirty journal would be replayed by the kernel
        at mount and could undo or corrupt an in-place patch."""
        attributes, _last, info_block = struct.unpack_from('>III', self.header, 4)
        if not attributes & (1 << 13):
            return False, True
        self.f.seek(info_block * self.bs)
        jib = self.f.read(52)
        offset, _size = struct.unpack_from('>QQ', jib, 36)
        self.f.seek(offset)
        jh = self.f.read(24)
        fmt = '<' if jh[4:8] == b'\x78\x56\x34\x12' else '>'
        start, end = struct.unpack_from(fmt + 'QQ', jh, 8)
        return True, start == end

    # ---- B-tree helpers -------------------------------------------------
    def _leaves(self, fork):
        hdr = fork.read(0, 512)
        first_leaf = struct.unpack_from('>I', hdr, 14 + 10)[0]
        node_size = struct.unpack_from('>H', hdr, 14 + 18)[0]
        node, seen = first_leaf, set()
        while node:
            if node in seen:
                raise ValueError('B-tree loop')
            seen.add(node)
            b = fork.read(node * node_size, node_size)
            if b[8] != 0xFF:
                raise ValueError('not a leaf node')
            for i in range(struct.unpack_from('>H', b, 10)[0]):
                off = struct.unpack_from('>H', b, node_size - 2 * (i + 1))[0]
                yield node * node_size + off, b, off
            node = struct.unpack_from('>I', b, 0)[0]

    def overflow_extents(self, cnid, forktype, start_block):
        if self._ovf is None:
            self._ovf = {}
            for _pos, b, off in self._leaves(self.extfork):
                kl, ft, _pad, fid, sb = struct.unpack_from('>HBBII', b, off)
                ext = [struct.unpack_from('>II', b, off + 2 + kl + 8 * i) for i in range(8)]
                self._ovf[(fid, ft, sb)] = [e for e in ext if e[1]]
        return self._ovf.get((cnid, forktype, start_block))

    def records(self):
        """dict (parent_cnid, name) -> record dict; also by cnid for folders."""
        if self._records is None:
            recs = {}
            for pos, b, off in self._leaves(self.catalog):
                kl, parent, nl = struct.unpack_from('>HIH', b, off)
                name = b[off + 8:off + 8 + 2 * nl].decode('utf-16-be')
                p = off + ((kl + 3) & ~1)
                typ = struct.unpack_from('>H', b, p)[0]
                if typ not in (1, 2):
                    continue
                raw = b[p:p + (88 if typ == 1 else 248)]
                recs[(parent, name)] = dict(
                    type=typ, parent=parent, name=name,
                    cnid=struct.unpack_from('>I', raw, 8)[0], raw=raw,
                    # logical position of the record inside the catalog fork
                    catalog_pos=pos - off + p)
            self._records = recs
        return self._records

    def lookup(self, path):
        recs, parent, rec = self.records(), 2, None
        parts = [p for p in path.replace('\\', '/').split('/') if p]
        for i, part in enumerate(parts):
            rec = recs.get((parent, part))
            if rec is None:
                raise FileNotFoundError(path)
            if i < len(parts) - 1 and rec['type'] != 1:
                raise NotADirectoryError(path)
            parent = rec['cnid']
        return rec

    def listdir(self, path):
        cnid = 2 if path.strip('/') == '' else self.lookup(path)['cnid']
        return sorted((r for (p, _), r in self.records().items() if p == cnid),
                      key=lambda r: r['name'])

    def data_fork(self, rec):
        if rec['type'] != 2:
            raise IsADirectoryError(rec['name'])
        return Fork(self, rec['raw'][88:168], rec['cnid'], 0)

    def read_file(self, path):
        return self.data_fork(self.lookup(path)).read()

    @staticmethod
    def perms(rec):
        uid, gid, admin, owner, mode = struct.unpack_from('>IIBBH', rec['raw'], 32)
        return dict(uid=uid, gid=gid, admin_flags=admin, owner_flags=owner, mode=mode)

    def catalog_image_offset(self, logical_pos):
        """Absolute image offset of a byte of the catalog file."""
        for a, n in self.catalog.extents:
            if logical_pos < n * self.bs:
                return a * self.bs + logical_pos
            logical_pos -= n * self.bs
        raise ValueError('outside catalog')


def stat(vol, path):
    rec = vol.lookup(path)
    info = dict(path=path, type='dir' if rec['type'] == 1 else 'file', cnid=rec['cnid'], **vol.perms(rec))
    info['mode'] = oct(info['mode'])
    if rec['type'] == 2:
        fork = vol.data_fork(rec)
        info.update(size=fork.size, allocated=fork.blocks * vol.bs,
                    slack=fork.blocks * vol.bs - fork.size,
                    extents=[dict(start_block=a, blocks=n, image_offset=a * vol.bs) for a, n in fork.extents],
                    size_field_image_offset=vol.catalog_image_offset(rec['catalog_pos'] + 88),
                    sha256=hashlib.sha256(fork.read()).hexdigest() if fork.size < (64 << 20) else None)
    return info


def main(argv):
    if len(argv) < 3:
        raise SystemExit(__doc__)
    vol = Volume(argv[1])
    cmd = argv[2]
    if cmd == 'info':
        print('signature', vol.sig.decode(), 'block', vol.bs, 'blocks', vol.total_blocks, 'free', vol.free_blocks,
              'files+dirs', len(vol.records()))
    elif cmd == 'ls':
        for r in vol.listdir(argv[3]):
            size = vol.data_fork(r).size if r['type'] == 2 else '-'
            print('%s %6o %10s %s' % ('d' if r['type'] == 1 else '-', vol.perms(r)['mode'], size, r['name']))
    elif cmd == 'stat':
        import json
        print(json.dumps(stat(vol, argv[3]), indent=1))
    elif cmd == 'cat':
        open(argv[4], 'xb').write(vol.read_file(argv[3]))
    else:
        raise SystemExit(__doc__)


if __name__ == '__main__':
    main(sys.argv)
