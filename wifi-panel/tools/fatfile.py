#!/usr/bin/env python3
"""A file inside a FAT32 partition of a raw disk image, as a seek/read/write
object (no mounting). Used to reach ios6/ROOTFS.HFS inside the emulator card
work\\qemu\\sd\\virtual-sd.img in place. Writes never change the file's size
or the FAT: only bytes inside the existing cluster chain can be written."""
import struct


class FatFile:
    def __init__(self, disk_path, inner, writable=False):
        self.f = f = open(disk_path, 'r+b' if writable else 'rb')
        mbr = f.read(512)
        if mbr[510:512] != b'\x55\xaa':
            raise ValueError('no MBR')
        ptype, start = mbr[446 + 4], struct.unpack_from('<I', mbr, 446 + 8)[0]
        if ptype not in (0x0B, 0x0C):
            raise ValueError('first partition is not FAT32')
        self.base = base = start * 512
        f.seek(base)
        bpb = f.read(512)
        bps, spc, res, nfats = struct.unpack_from('<HBHB', bpb, 11)
        fatsz, root = struct.unpack_from('<I', bpb, 36)[0], struct.unpack_from('<I', bpb, 44)[0]
        if bps != 512 or bpb[82:87] != b'FAT32':
            raise ValueError('not a 512-byte-sector FAT32 volume')
        self.csize = spc * 512
        self.fat_off = base + res * 512
        self.data_off = base + (res + nfats * fatsz) * 512
        cluster, size = root, None
        parts = [p for p in inner.replace('\\', '/').split('/') if p]
        for i, part in enumerate(parts):
            cluster, size, is_dir = self._find(cluster, part)
            if is_dir != (i < len(parts) - 1):
                raise FileNotFoundError(inner)
        self.size = size
        chain = self._chain(cluster)
        if len(chain) * self.csize < size:
            raise ValueError('cluster chain shorter than the file')
        # merge the chain into (file offset, disk offset, length) runs
        self.runs = []
        for i, c in enumerate(chain):
            disk = self.data_off + (c - 2) * self.csize
            if self.runs and self.runs[-1][1] + self.runs[-1][2] == disk:
                self.runs[-1][2] += self.csize
            else:
                self.runs.append([i * self.csize, disk, self.csize])
        self.pos = 0

    def _chain(self, cluster):
        out, seen = [], set()
        while 2 <= cluster < 0x0FFFFFF8:
            if cluster in seen:
                raise ValueError('FAT loop')
            seen.add(cluster)
            out.append(cluster)
            self.f.seek(self.fat_off + 4 * cluster)
            cluster = struct.unpack('<I', self.f.read(4))[0] & 0x0FFFFFFF
        return out

    def _find(self, dir_cluster, name):
        stem, _, ext = name.upper().partition('.')
        want = stem.ljust(8).encode() + ext.ljust(3).encode()      # 8.3 names only
        for c in self._chain(dir_cluster):
            self.f.seek(self.data_off + (c - 2) * self.csize)
            block = self.f.read(self.csize)
            for i in range(0, len(block), 32):
                e = block[i:i + 32]
                if e[0] == 0:
                    raise FileNotFoundError(name)
                if e[0] == 0xE5 or e[11] & 0x0F == 0x0F or e[11] & 0x08:
                    continue
                if e[:11] == want:
                    first = struct.unpack_from('<H', e, 20)[0] << 16 | struct.unpack_from('<H', e, 26)[0]
                    return first, struct.unpack_from('<I', e, 28)[0], bool(e[11] & 0x10)
        raise FileNotFoundError(name)

    def _pieces(self, pos, n):
        if pos < 0 or pos + n > self.size:
            raise ValueError('outside the file')
        for start, disk, length in self.runs:
            if n and start <= pos < start + length:
                take = min(n, start + length - pos)
                yield disk + pos - start, take
                pos += take
                n -= take

    def seek(self, pos):
        self.pos = pos

    def read(self, n):
        n = max(0, min(n, self.size - self.pos))
        out = bytearray()
        for disk, take in self._pieces(self.pos, n):
            self.f.seek(disk)
            out += self.f.read(take)
        self.pos += len(out)
        return bytes(out)

    def write(self, data):
        done = 0
        for disk, take in self._pieces(self.pos, len(data)):
            self.f.seek(disk)
            self.f.write(data[done:done + take])
            done += take
        self.pos += done
        return done

    def flush(self):
        self.f.flush()

    def fileno(self):
        return self.f.fileno()

    def close(self):
        self.f.close()
