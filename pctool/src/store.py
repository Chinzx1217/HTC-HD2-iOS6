"""The permanent storage of the phone (ios6\\HD2DATA.BIN): the system as the phone sees it, ROOTFS.HFS below and the changed pages above.

A change is collected in memory and becomes one new state: first the new pages, into places that nothing uses, then the map, then the
first page. Broken off anywhere, the old state is still there and complete. ROOTFS.HFS is never written.
Undo: the old pages stay in their places until the next change, so the old map is all that the undo file keeps.
"""
import ctypes
import hashlib
import mmap
import os
import struct
import zlib
from ctypes import wintypes

import hfs

PG, ENT, NONE = 4096, 508, 0xFFFFFFFF
MAGIC, CHUNK, CONTROL = b'HD2PERS1', 0x4B4E4843, 0x4C544E43
SUPER = struct.Struct('<8sIIQ16sIIIIIIIIIIIIIII')
FIELDS = ('magic version bytes generation nonce file_pages base_pages volume_pages chunks map_start data_start slots flags base_id '
          'pristine_start pristine_count guard_start guard_count guard_crc place_crc').split()
HOME, PRESENT, CAT_AT = 1056, 1056 + 512, SUPER.size
LEAVE = 8192                                    # places that stay free for the phone itself
UNDO = struct.Struct('<8s16sII')                # mark, nonce, pages in the old map, place_crc; then CRC-32 of the rest; the old map; SHA-256 of each new state


class Damaged(Exception):
    pass


crc = zlib.crc32


def place_crc(runs):
    return crc(b''.join(struct.pack('<II', c, n) for c, n in runs))


def retrieval(path):
    """[(first cluster, clusters)] of a file on a FAT32 card, touching runs joined; None on another file system"""
    k = ctypes.WinDLL('kernel32', use_last_error=True)
    k.CreateFileW.restype = wintypes.HANDLE
    k.CreateFileW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD, ctypes.c_void_p, wintypes.DWORD, wintypes.DWORD, wintypes.HANDLE]
    k.DeviceIoControl.argtypes = [wintypes.HANDLE, wintypes.DWORD, ctypes.c_void_p, wintypes.DWORD, ctypes.c_void_p, wintypes.DWORD,
                                  ctypes.POINTER(wintypes.DWORD), ctypes.c_void_p]
    k.CloseHandle.argtypes = [wintypes.HANDLE]
    kind = ctypes.create_unicode_buffer(32)
    k.GetVolumeInformationW(ctypes.c_wchar_p(path[:3]), None, 0, None, None, None, kind, 32)
    if kind.value != 'FAT32':
        return None
    h = k.CreateFileW(path, 0x80000000, 7, None, 3, 0, None)
    if h in (None, ctypes.c_void_p(-1).value):
        raise ctypes.WinError(ctypes.get_last_error())
    out, start, buf, got = [], 0, ctypes.create_string_buffer(16 + 16 * 4096), wintypes.DWORD()
    try:
        while True:
            vcn = ctypes.c_longlong(start)
            ok = k.DeviceIoControl(h, 0x00090073, ctypes.byref(vcn), 8, buf, len(buf), ctypes.byref(got), None)
            err = ctypes.get_last_error()
            if not ok and err != 234:
                raise ctypes.WinError(err)
            n, at = struct.unpack_from('<I4xq', buf, 0)
            for i in range(n):
                nxt, lcn = struct.unpack_from('<qq', buf, 16 + 16 * i)
                if lcn < 0:
                    raise Damaged('a part of the file has no place on the card')
                if out and out[-1][0] + out[-1][1] == lcn + 2:
                    out[-1][1] += nxt - at
                else:
                    out.append([lcn + 2, nxt - at])
                at = nxt
            if ok:
                return out
            start = at
    finally:
        k.CloseHandle(h)


class Direct:
    """reads a file from the card itself, not from the memory of Windows"""

    def __init__(self, path):
        self.k = k = ctypes.WinDLL('kernel32', use_last_error=True)
        k.CreateFileW.restype = wintypes.HANDLE
        k.CreateFileW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD, ctypes.c_void_p, wintypes.DWORD, wintypes.DWORD, wintypes.HANDLE]
        k.SetFilePointerEx.argtypes = [wintypes.HANDLE, ctypes.c_longlong, ctypes.c_void_p, wintypes.DWORD]
        k.ReadFile.argtypes = [wintypes.HANDLE, ctypes.c_void_p, wintypes.DWORD, ctypes.POINTER(wintypes.DWORD), ctypes.c_void_p]
        k.CloseHandle.argtypes = [wintypes.HANDLE]
        self.h = k.CreateFileW(path, 0x80000000, 3, None, 3, 0x20000000, None)
        if self.h in (None, ctypes.c_void_p(-1).value):
            raise ctypes.WinError(ctypes.get_last_error())
        self.buf = mmap.mmap(-1, 1 << 20)       # begins at a page, as such reads need it
        self.at = ctypes.c_char.from_buffer(self.buf)

    def read(self, pos, n):
        """pos and n are whole pages, n up to 1 MB"""
        got = wintypes.DWORD()
        if not self.k.SetFilePointerEx(self.h, pos, None, 0) or not self.k.ReadFile(self.h, ctypes.addressof(self.at), n, ctypes.byref(got), None) or got.value != n:
            raise OSError('reading back failed')
        return self.buf[:n]

    def close(self):
        del self.at
        self.buf.close()
        self.k.CloseHandle(self.h)


def chunk_page(index, generation, nonce, entries):
    body = bytearray(struct.pack('<IIQIIII', CHUNK, index, generation, crc(nonce), 0, 0, 0))
    for slot, c in entries:
        body += struct.pack('<II', slot, c)
    body = body.ljust(PG, b'\0')
    struct.pack_into('<I', body, 28, crc(bytes(body)))
    return bytes(body)


def super_page(s, home, present, catalog):
    p = bytearray(SUPER.pack(*[s[k] for k in FIELDS])).ljust(PG, b'\0')
    struct.pack_into('<I', p, CAT_AT, catalog)
    p[HOME:HOME + 512], p[PRESENT:PRESENT + 512] = home, present
    struct.pack_into('<I', p, PG - 4, crc(bytes(p[:PG - 4])))
    return bytes(p)


def packed(table):
    return b''.join(struct.pack('<III', k, *table[k]) for k in sorted(table))


class View:
    """seek/read/write; commit() makes the writes one new state. base, data = open files; opened(): a reader for reading back"""
    replays = True

    def __init__(self, base, data, journal=True):
        self.b, self.d, self.pos, self.new = base, data, 0, {}
        self.s, self.pinned = None, set()
        for i in (0, 1):
            p = self.pages(i, 1)
            s = dict(zip(FIELDS, SUPER.unpack_from(p)))
            if s['magic'] == MAGIC and s['version'] == 1 and struct.unpack_from('<I', p, PG - 4)[0] == crc(p[:PG - 4]) and (
                    not self.s or s['generation'] > self.s['generation']):
                self.s, self.raw = s, p
        if not self.s:
            raise Damaged('no valid first page')
        s = self.s
        self.home, self.present = bytearray(self.raw[HOME:HOME + 512]), bytearray(self.raw[PRESENT:PRESENT + 512])
        self.catalog, self.size, self.map = struct.unpack_from('<I', self.raw, CAT_AT)[0], s['volume_pages'] * PG, {}
        table = self.pages(s['map_start'], 2 * s['chunks'])
        for i in range(s['chunks']):
            if self.present[i >> 3] >> (i & 7) & 1:
                at = (2 * i + (self.home[i >> 3] >> (i & 7) & 1)) * PG
                p = table[at:at + PG]
                if struct.unpack_from('<II', p) != (CHUNK, i) or struct.unpack_from('<I', p, 28)[0] != crc(p[:28] + bytes(4) + p[32:]):
                    raise Damaged('map block %d' % i)
                for k, (slot, c) in enumerate(struct.iter_unpack('<II', p[32:])):
                    if slot:
                        self.map[i * ENT + k] = (slot - 1, c)
        g = self.pages(s['guard_start'], -(-s['guard_count'] // 512))[:8 * s['guard_count']]
        if crc(g) != s['guard_crc']:
            raise Damaged('list of sealed files')
        self.guards = list(struct.iter_unpack('<II', g))
        if journal:
            replay(self)

    def pages(self, n, count):
        self.d.seek(n * PG)
        p = self.d.read(count * PG)
        if len(p) != count * PG:
            raise Damaged('too short')
        return p

    def sound(self, size):
        """the list of places fits the file: every place inside, none used twice, no sealed file touched. size = length of HD2DATA.BIN"""
        s, slots = self.s, [slot for slot, _c in self.map.values()]
        if (s['file_pages'] * PG != size or s['data_start'] + s['slots'] > s['file_pages'] or len(set(slots)) != len(slots) or
                slots and max(slots) >= s['slots'] or any(self.sealed(p) for p in self.map)):
            raise Damaged('list of places')

    def control(self):
        """(starts that did not settle, request: 1 = without it once, 2 = empty at the next start)"""
        c = self.pages(2, 1)[:512]
        good = struct.unpack_from('<II', c) == (CONTROL, crc(self.s['nonce'])) and crc(c[:508]) == struct.unpack_from('<I', c, 508)[0]
        return struct.unpack_from('<II', c, 8) if good else (0, 0)

    def get(self, page):
        if page in self.new:
            return self.new[page]
        if page in self.map:
            slot, want = self.map[page]
            p = self.pages(self.s['data_start'] + slot, 1)
            if crc(p) != want:
                raise Damaged('page %d' % page)
            return p
        if page < self.s['base_pages']:
            self.b.seek(page * PG)
            return self.b.read(PG)
        return bytes(PG)

    def seek(self, pos):
        self.pos = pos

    def read(self, n):
        n, out = max(0, min(n, self.size - self.pos)), bytearray()
        while len(out) < n:
            page, o = divmod(self.pos + len(out), PG)
            left, last = n - len(out), page
            if page in self.new:
                out += self.new[page][o:o + left]
                continue
            if page in self.map:                # pages that lie one behind the other are read at once
                slot, most = self.map[page][0], page + min(255, (o + left - 1) // PG)
                while last < most and last + 1 not in self.new and self.map.get(last + 1, (0,))[0] == slot + last + 1 - page:
                    last += 1
                raw = self.pages(self.s['data_start'] + slot, last - page + 1)
                for k in range(page, last + 1):
                    if crc(raw[(k - page) * PG:(k - page + 1) * PG]) != self.map[k][1]:
                        raise Damaged('page %d' % k)
            else:
                inside = page < self.s['base_pages']
                most = page + min(255, (o + left - 1) // PG)
                while last < most and last + 1 not in self.new and last + 1 not in self.map and (last + 1 < self.s['base_pages']) == inside:
                    last += 1
                if inside:
                    self.b.seek(page * PG)
                    raw = self.b.read((last - page + 1) * PG)
                else:
                    raw = bytes((last - page + 1) * PG)
            out += raw[o:o + left]
        self.pos += n
        return bytes(out)

    def sealed(self, page):
        return any(a <= page < a + n for a, n in self.guards)

    def write(self, data):
        if self.pos + len(data) > self.size:
            raise ValueError('outside the volume')
        done = 0
        while done < len(data):
            page, o = divmod(self.pos + done, PG)
            part = data[done:done + PG - o]
            if self.sealed(page):
                raise PermissionError('a file that the system seals')
            old = self.new.get(page)
            if len(part) < PG or old is None and (page in self.map or page < self.s['base_pages']):
                old = self.get(page)
            if old is None or old[o:o + len(part)] != part:
                self.new[page] = bytes(old[:o]) + part + bytes(old[o + len(part):]) if len(part) < PG else bytes(part)
            done += len(part)
        self.pos += done
        return done

    def used(self):
        return {slot for slot, _c in self.map.values()} | set(range(self.s['pristine_count'])) | self.pinned

    def places(self):
        """how many new pages fit"""
        return self.s['slots'] - len(self.used()) - LEAVE

    def state(self):
        return hashlib.sha256(self.raw + packed(self.map)).digest()

    def commit(self, drop=(), step=lambda *_: None, sync=None, before=lambda _state: None, place=None):
        """drop = pages of the volume that hold nothing any more. before(state) is called ahead of the first write.
        Returns [(place in the file, CRC)] of everything written"""
        used, now = self.used(), dict(self.map)
        drop = [p for p in drop if p in now and p not in self.new and not self.sealed(p)]
        if not self.new and not drop:
            return []
        if self.s['slots'] - len(used) - len(self.new) < LEAVE:
            raise MemoryError
        pages, slot = [], -1
        for page, data in sorted(self.new.items()):
            slot += 1
            while slot in used:
                slot += 1
            assert slot < self.s['slots']
            pages.append((self.s['data_start'] + slot, data))
            now[page] = (slot, crc(data))
        for p in drop:
            del now[p]
        return self._write(now, pages, step, sync or self.sync, before, place)

    def _write(self, now, pages, step, sync, before, place=None):
        s = dict(self.s, generation=self.s['generation'] + 1)
        if place is not None:
            s['place_crc'] = place
        home, present, maps = bytearray(self.home), bytearray(self.present), []
        for i in sorted({p // ENT for p in now.keys() ^ self.map.keys()} | {p // ENT for p in now.keys() & self.map.keys() if now[p] != self.map[p]}):
            home[i >> 3] ^= 1 << (i & 7)
            present[i >> 3] |= 1 << (i & 7)
            maps.append((s['map_start'] + 2 * i + (home[i >> 3] >> (i & 7) & 1),
                         chunk_page(i, s['generation'], s['nonce'], [(now[k][0] + 1, now[k][1]) if k in now else (0, 0) for k in range(i * ENT, (i + 1) * ENT)])))
        raw = super_page(s, home, present, self.catalog)
        before(hashlib.sha256(raw + packed(now)).digest())
        joined = []                             # [first page, [bytes]] up to 1 MB at once
        for n, data in pages + sorted(maps):
            if joined and joined[-1][0] + len(joined[-1][1]) == n and len(joined[-1][1]) < 256:
                joined[-1][1].append(data)
            else:
                joined.append([n, [data]])
        for k, (n, part) in enumerate(joined):
            step(k, len(joined) + 1)
            self.d.seek(n * PG)
            self.d.write(b''.join(part))
            if k % 8 == 7:
                sync()
        sync()                                  # everything else is on the card before the first page changes
        at = s['generation'] & 1
        self.d.seek(at * PG)
        self.d.write(raw)
        sync()
        self.s, self.raw, self.home, self.present, self.map, self.new = s, raw, home, present, now, {}
        return [(n, crc(data)) for n, data in pages + maps] + [(at, crc(raw))]

    def sync(self):
        self.d.flush()
        os.fsync(self.d.fileno())

    def close(self):
        self.d.close()
        self.b.close()


def read_back(written, read, step=lambda *_: None):
    """written = what commit returned; read(place, bytes)"""
    written, i = sorted(written), 0
    while i < len(written):
        step(i, len(written))
        k = i + 1
        while k < len(written) and k - i < 256 and written[k][0] == written[i][0] + k - i:
            k += 1
        raw = read(written[i][0] * PG, (k - i) * PG)
        for j in range(i, k):
            if crc(raw[(j - i) * PG:(j - i + 1) * PG]) != written[j][1]:
                raise OSError('reading back gave other bytes')
        i = k


def undo_head(view):
    body = packed(view.map)
    return UNDO.pack(b'HD2UNDO2', view.s['nonce'], len(view.map), view.s['place_crc']) + struct.pack('<I', crc(body)) + body


def undo_read(data):
    """(nonce, place_crc, old map, [new states]) or None"""
    if len(data) < UNDO.size + 4:
        return None
    mark, nonce, n, place = UNDO.unpack_from(data)
    at = UNDO.size + 4
    body = data[at:at + 12 * n]
    if mark != b'HD2UNDO2' or len(body) != 12 * n or crc(body) != struct.unpack_from('<I', data, UNDO.size)[0]:
        return None
    rest = data[at + 12 * n:]
    return nonce, place, {k: (slot, c) for k, slot, c in struct.iter_unpack('<III', body)}, [rest[k:k + 32] for k in range(0, len(rest) - 31, 32)]


def undo_fits(view, old):
    return old and old[0] == view.s['nonce'] and view.state() in old[3]


def undo(view, old, step=lambda *_: None, sync=None):
    """the old map as a new state; every old page is looked at first. view without its journal played back"""
    was = old[2]
    changed = [k for k in was if view.map.get(k) != was[k]]
    for i, k in enumerate(changed):
        if crc(view.pages(view.s['data_start'] + was[k][0], 1)) != was[k][1]:
            raise Damaged('an old page is gone')
    return view._write(was, [], step, sync or view.sync, lambda _s: None)


def replay(view):
    """Finish what HFS has in its journal, as the phone does at its start. Pages change in memory only"""
    view.seek(1024)
    h = view.read(512)
    if not struct.unpack_from('>I', h, 4)[0] & 1 << 13:
        return 0
    bs, block = struct.unpack_from('>I', h, 40)[0], struct.unpack_from('>I', h, 12)[0]
    view.seek(block * bs)
    jib = view.read(52)
    if struct.unpack_from('>I', jib)[0] & 4:    # not made yet: the phone does it at its first start
        return 0
    at, size = struct.unpack_from('>QQ', jib, 36)
    view.seek(at)
    jh = bytearray(view.read(512))
    magic, endian, start, end, jsize, blhdr, check, unit, _seq = struct.unpack_from('<IIqqqiiiI', jh)
    if magic != 0x4A4E4C78 or endian != 0x12345678 or jsize != size:
        raise Damaged('journal header')

    def total(data):
        c = 0
        for x in data:
            c = ((c << 8) ^ (c + x)) & NONE
        return ~c & NONE

    def ring(pos, n):
        out = b''
        while len(out) < n:
            if pos >= size:
                pos = unit + pos - size
            view.seek(at + pos)
            part = view.read(min(n - len(out), size - pos))
            out += part
            pos += len(part)
        return out, pos
    if total(bytes(jh[:36]) + bytes(4) + bytes(jh[40:44])) != check & NONE:
        raise Damaged('journal header')
    start, end = (unit if x == size else x for x in (start, end))
    if start == end:
        return 0
    pos, last, beyond, writes, count = start, 0, False, [], 0
    while True:
        beyond = beyond or pos == end
        head, data = ring(pos, blhdr)
        most, n, used, c, _flags = struct.unpack_from('<HHiii', head)
        seq = struct.unpack_from('<I', head, 28)[0]
        if total(head[:8] + bytes(4) + head[12:32]) != c & NONE or (last and seq and seq not in (last, last + 1)) or not 0 < n <= most or (beyond and not seq):
            if beyond:
                break                           # nothing newer than the header knows
            raise Damaged('journal at %d' % pos)
        last = seq
        for i in range(1, n):
            number, length, want = struct.unpack_from('<qiI', head, 16 + 16 * i)
            part, data = ring(data, length)
            if number != -1:
                if want and total(part) != want:
                    raise Damaged('journal entry')
                writes.append((number * unit, part))
        pos += used
        if pos >= size:
            pos = pos % size + unit
        count += 1
        if count > size // unit:
            raise Damaged('journal without end')
    for o, data in writes:
        view.seek(o)
        view.write(data)
    struct.pack_into('<qq', jh, 8, pos, pos)
    struct.pack_into('<i', jh, 36, 0)
    struct.pack_into('<I', jh, 36, total(bytes(jh[:44])))
    view.seek(at)
    view.write(bytes(jh))
    return count


def base_id(f):
    """what the phone compares to know that both files belong together"""
    v = hfs.Volume(f)
    one = crc(v.header)
    for a, n in v.alloc.extents:
        f.seek(a * v.bs)
        one = crc(f.read(n * v.bs), one)
    return one
