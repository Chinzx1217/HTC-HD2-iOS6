"""persist.py CMD TARGET [options]     TARGET = the mounted card like G:, a card image, or a folder with ROOTFS.HFS in it (tests)
  create TARGET [--mb N] [--write]   make ios6\\HD2DATA.BIN (default 1024 MB, at least 500 MB of the card stay free). Without --write: plan and check only
  info   TARGET                      state, sizes, how much is used
  check  TARGET                      reads everything and compares every checksum
  off-once | empty TARGET --write    the next start goes without it / starts it empty (as it was made)
  adopt  TARGET --write              after HD2DATA.BIN was copied to another card or moved: note its new place
  remove TARGET --write              deletes HD2DATA.BIN (only this file). Everything that was kept in it is gone
         remove and empty refuse while photos are in it. --saved FILE.zip = compare with the zip of photovol\\photos.py save now and go on only
         when all of it is in there; --lose-photos = without them
ROOTFS.HFS is only read, never written. No other file of the card is touched.
Once HD2DATA.BIN exists, card tools must change the system through View below, not in ROOTFS.HFS."""
import os
import re
import struct
import sys
import zlib

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path[:0] = [W + r'\wifi-panel\tools', os.path.dirname(os.path.abspath(__file__))]
import fatfile  # noqa: E402
import hfs  # noqa: E402
import hfsedit  # noqa: E402

PG, ENT, NONE = 4096, 508, 0xFFFFFFFF
MAGIC, CHUNK, CONTROL = b'HD2PERS1', 0x4B4E4843, 0x4C544E43
SUPER = struct.Struct('<8sIIQ16sIIIIIIIIIIIIIII')
FIELDS = ('magic version bytes generation nonce file_pages base_pages volume_pages chunks map_start data_start slots flags base_id '
          'pristine_start pristine_count guard_start guard_count guard_crc place_crc').split()
HOME, PRESENT, CAT_AT = 1056, 1056 + 512, SUPER.size            # reserved[0] = CRC of the base's catalog, for these tools only
KEEP_FREE, JOURNAL = 500 << 20, 4 << 20


def stop(text):
    sys.exit('STOP: %s; nothing written' % text)


def crc(data, start=0):
    return zlib.crc32(data, start)


# ---- the file on the card ----
class Place:
    """Where the two files are: a drive letter, a card image or a plain folder."""

    def __init__(self, target):
        self.t = target.rstrip('\\')
        self.kind = 'drive' if len(self.t) == 2 else 'folder' if os.path.isdir(self.t) else 'image'
        if self.kind == 'drive' and not os.path.isfile(self.t + r'\XNUNEW\zImage'):
            stop('this is not the HD2 card')
        self.dir = self.t + r'\ios6' if self.kind == 'drive' else self.t
        self.data = self.dir + r'\HD2DATA.BIN'

    def base(self):
        return fatfile.FatFile(self.t, 'ios6/ROOTFS.HFS') if self.kind == 'image' else open(self.dir + r'\ROOTFS.HFS', 'rb')

    def exists(self):
        if self.kind != 'image':
            return os.path.exists(self.data)
        try:
            fatfile.FatFile(self.t, 'ios6/HD2DATA.BIN').close()
            return True
        except FileNotFoundError:
            return False

    def open(self, writable=False):
        if self.kind == 'image':
            if writable:
                import rootfs_patch
                if rootfs_patch.qemu_running():
                    stop('quit the emulator first')
            return fatfile.FatFile(self.t, 'ios6/HD2DATA.BIN', writable)
        return open(self.data, 'r+b' if writable else 'rb')

    def free(self):
        if self.kind == 'image':
            f = Fat(self.t)
            return sum(1 for c in range(2, f.clusters + 2) if not f.fat[c] & 0x0FFFFFFF) * f.csize
        import shutil
        return shutil.disk_usage(self.dir).free

    def runs(self):
        """[(first cluster, clusters)] of HD2DATA.BIN, touching runs joined"""
        if self.kind == 'folder':
            return []
        if self.kind == 'image':
            f = fatfile.FatFile(self.t, 'ios6/HD2DATA.BIN')
            raw = [((d - f.data_off) // f.csize + 2, n // f.csize) for _o, d, n in f.runs]
            f.close()
        else:
            raw = retrieval(self.data)
        out = []
        for c, n in raw:
            if out and out[-1][0] + out[-1][1] == c:
                out[-1][1] += n
            else:
                out.append([c, n])
        return out


def place_crc(runs):
    return crc(b''.join(struct.pack('<II', c, n) for c, n in runs))


def retrieval(path):
    """FSCTL_GET_RETRIEVAL_POINTERS; on FAT32 LCN 0 is cluster 2"""
    import ctypes
    from ctypes import wintypes
    k = ctypes.WinDLL('kernel32', use_last_error=True)
    k.CreateFileW.restype = wintypes.HANDLE
    k.CreateFileW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD, ctypes.c_void_p, wintypes.DWORD, wintypes.DWORD, wintypes.HANDLE]
    k.DeviceIoControl.argtypes = [wintypes.HANDLE, wintypes.DWORD, ctypes.c_void_p, wintypes.DWORD, ctypes.c_void_p, wintypes.DWORD, ctypes.POINTER(wintypes.DWORD), ctypes.c_void_p]
    k.CloseHandle.argtypes = [wintypes.HANDLE]
    fs = ctypes.create_unicode_buffer(32)
    k.GetVolumeInformationW(path[:3], None, 0, None, None, None, fs, 32)
    if fs.value != 'FAT32':
        raise SystemExit('the card is %s, not FAT32' % fs.value)
    h = k.CreateFileW(path, 0x80000000, 7, None, 3, 0, None)
    if h in (None, ctypes.c_void_p(-1).value):
        raise ctypes.WinError(ctypes.get_last_error())
    out, start, buf, got = [], 0, ctypes.create_string_buffer(16 + 16 * 4096), wintypes.DWORD()
    try:
        while True:
            vcn = ctypes.c_longlong(start)
            ok = k.DeviceIoControl(h, 0x00090073, ctypes.byref(vcn), 8, buf, len(buf), ctypes.byref(got), None)
            err = ctypes.get_last_error()
            if not ok and err not in (234,):
                raise ctypes.WinError(err)
            n, at = struct.unpack_from('<I4xq', buf, 0)
            for i in range(n):
                nxt, lcn = struct.unpack_from('<qq', buf, 16 + 16 * i)
                if lcn < 0:
                    raise SystemExit('a part of the file has no place on the card')
                out.append((lcn + 2, nxt - at))
                at = nxt
            if ok:
                return out
            start = at
    finally:
        k.CloseHandle(h)


class Fat:
    """Just enough FAT32 to put one new file into a card image (emulator). Plain card: Windows does it."""

    def __init__(self, disk, writable=False):
        self.f = f = open(disk, 'r+b' if writable else 'rb')
        self.base = struct.unpack_from('<I', f.read(512), 454)[0] * 512
        f.seek(self.base)
        b = f.read(512)
        self.spc, res, self.nfats = struct.unpack_from('<BHB', b, 13)
        self.fatsz, self.root, self.info = struct.unpack_from('<I', b, 36)[0], struct.unpack_from('<I', b, 44)[0], struct.unpack_from('<H', b, 48)[0]
        total = struct.unpack_from('<I', b, 32)[0]
        assert b[82:87] == b'FAT32' and struct.unpack_from('<H', b, 11)[0] == 512
        self.csize, self.fat_at = self.spc * 512, self.base + res * 512
        self.data = self.fat_at + self.nfats * self.fatsz * 512
        self.clusters = (total - res - self.nfats * self.fatsz) // self.spc
        f.seek(self.fat_at)
        self.fat = list(struct.unpack('<%dI' % (self.clusters + 2), f.read(4 * (self.clusters + 2))))

    def create(self, size):
        """HD2DATA.BIN in ios6, in one piece; content is whatever was there"""
        n = -(-size // self.csize)
        run = first = 0
        for c in range(2, self.clusters + 2):
            run = 0 if self.fat[c] & 0x0FFFFFFF else run + 1
            if run == n:
                first = c - n + 1
                break
        if not first:
            stop('no free piece of %d MB in one run on the image' % (size >> 20))
        find = fatfile.FatFile.__new__(fatfile.FatFile)
        find.f, find.csize, find.data_off, find.fat_off = self.f, self.csize, self.data, self.fat_at
        folder, _s, is_dir = find._find(self.root, 'ios6')
        assert is_dir
        entry = None
        for c in find._chain(folder):
            self.f.seek(self.data + (c - 2) * self.csize)
            block = self.f.read(self.csize)
            for i in range(0, len(block), 32):
                if block[i] in (0, 0xE5):
                    entry = self.data + (c - 2) * self.csize + i
                    break
            if entry:
                break
        if not entry:
            stop('no free entry in the ios6 folder of the image')
        chain = struct.pack('<%dI' % n, *(list(range(first + 1, first + n)) + [0x0FFFFFFF]))
        for k in range(self.nfats):
            self.f.seek(self.fat_at + k * self.fatsz * 512 + 4 * first)
            self.f.write(chain)
        self.f.seek(entry)                  # date 1 Jan 2013, archive
        self.f.write(b'HD2DATA BIN' + bytes([0x20, 0, 0]) + struct.pack('<HHHHHHHI', 0, 0x4221, 0x4221, first >> 16, 0, 0x4221, first & 0xFFFF, size))
        self.f.seek(self.base + self.info * 512 + 488)
        self.f.write(b'\xff' * 8)           # free count and hint: unknown
        self.f.close()


# ---- the overlay ----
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


def control_sector(nonce, attempts, request):
    c = bytearray(struct.pack('<IIII', CONTROL, crc(nonce), attempts, request)).ljust(512, b'\0')
    struct.pack_into('<I', c, 508, crc(bytes(c[:508])))
    return bytes(c)


def base_ids(v):
    """(what the kernel compares, CRC of the catalog)"""
    v.f.seek(1024)
    one = crc(v.f.read(512))
    for a, n in v.alloc.extents:
        v.f.seek(a * v.bs)
        one = crc(v.f.read(n * v.bs), one)
    cat = 0
    for a, n in v.catalog.extents:
        for k in range(0, n * v.bs, 1 << 20):
            v.f.seek(a * v.bs + k)
            cat = crc(v.f.read(min(1 << 20, n * v.bs - k)), cat)
    return one, cat


class View:
    """The root volume as the phone sees it: base + overlay. seek/read/write/flush/close, .size.
    Writes collect in memory; flush() makes them one new state, complete or not at all."""

    def __init__(self, base, data, journal=True):
        self.b, self.d, self.pos, self.new = base, data, 0, {}
        self.s = None
        for i in (0, 1):
            p = self.page(i)
            s = dict(zip(FIELDS, SUPER.unpack_from(p)))
            if s['magic'] == MAGIC and s['version'] == 1 and struct.unpack_from('<I', p, PG - 4)[0] == crc(p[:PG - 4]) and (
                    not self.s or s['generation'] > self.s['generation']):
                self.s, self.raw = s, p
        if not self.s:
            raise SystemExit('HD2DATA.BIN has no valid superblock')
        s = self.s
        self.home, self.present = bytearray(self.raw[HOME:HOME + 512]), bytearray(self.raw[PRESENT:PRESENT + 512])
        self.catalog, self.size, self.map = struct.unpack_from('<I', self.raw, CAT_AT)[0], s['volume_pages'] * PG, {}
        for i in range(s['chunks']):
            if self.present[i >> 3] >> (i & 7) & 1:
                p = self.page(s['map_start'] + 2 * i + (self.home[i >> 3] >> (i & 7) & 1))
                q = p[:28] + bytes(4) + p[32:]
                if struct.unpack_from('<II', p) != (CHUNK, i) or struct.unpack_from('<I', p, 28)[0] != crc(q):
                    raise SystemExit('map block %d is damaged' % i)
                for k, (slot, c) in enumerate(struct.iter_unpack('<II', p[32:])):
                    if slot:
                        self.map[i * ENT + k] = (slot - 1, c)
        g = self.pages(s['guard_start'], -(-s['guard_count'] // 512))[:8 * s['guard_count']]
        if crc(g) != s['guard_crc']:
            raise SystemExit('the list of sealed files is damaged')
        self.guards = list(struct.iter_unpack('<II', g))
        self.replayed = replay(self) if journal else 0

    def page(self, n):
        return self.pages(n, 1)

    def pages(self, n, count):
        self.d.seek(n * PG)
        p = self.d.read(count * PG)
        if len(p) != count * PG:
            raise SystemExit('HD2DATA.BIN is too short')
        return p

    def get(self, page):
        if page in self.new:
            return self.new[page]
        if page in self.map:
            return self.page(self.s['data_start'] + self.map[page][0])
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
            last = page
            while (last + 1) * PG < self.pos + n and last - page < 255 and last < self.s['base_pages'] and last not in self.new and last not in self.map:
                last += 1
            if last > page:                                 # a run of the base
                self.b.seek(page * PG + o)
                out += self.b.read(min((last - page) * PG - o, n - len(out)))
            else:
                out += self.get(page)[o:o + n - len(out)]
        self.pos += n
        return bytes(out)

    def write(self, data):
        if self.pos + len(data) > self.size:
            raise ValueError('outside the volume')
        done = 0
        while done < len(data):
            page, o = divmod(self.pos + done, PG)
            part = data[done:done + PG - o]
            if any(a <= page < a + n for a, n in self.guards):
                raise SystemExit('this belongs to a file the kernel seals; it can only be changed in ROOTFS.HFS, together with the kernel')
            old = self.get(page)
            if old[o:o + len(part)] != part:
                self.new[page] = old[:o] + part + old[o + len(part):]
            done += len(part)
        self.pos += done
        return done

    def flush(self):
        if not self.new:
            return
        s, used = self.s, {slot for slot, _c in self.map.values()} | set(range(self.s['pristine_count']))
        free = (k for k in range(s['slots']) if k not in used)
        if s['slots'] - len(used) < len(self.new) + 256:
            raise SystemExit('HD2DATA.BIN is full: %d pages needed' % len(self.new))
        now = dict(self.map)
        for page, data in sorted(self.new.items()):
            slot = next(free)
            self.d.seek((s['data_start'] + slot) * PG)
            self.d.write(data)
            now[page] = (slot, crc(data))
        s = dict(s, generation=s['generation'] + 1)
        home, present = bytearray(self.home), bytearray(self.present)
        for i in sorted({p // ENT for p in self.new}):
            home[i >> 3] ^= 1 << (i & 7)
            present[i >> 3] |= 1 << (i & 7)
            self.d.seek((s['map_start'] + 2 * i + (home[i >> 3] >> (i & 7) & 1)) * PG)
            self.d.write(chunk_page(i, s['generation'], s['nonce'], [(now[k][0] + 1, now[k][1]) if k in now else (0, 0) for k in range(i * ENT, (i + 1) * ENT)]))
        self.sync()                                         # everything before the superblock
        self.d.seek((s['generation'] & 1) * PG)
        self.d.write(super_page(s, home, present, self.catalog))
        self.sync()
        self.s, self.home, self.present, self.map, self.new = s, home, present, now, {}

    def sync(self):
        self.d.flush()
        try:
            os.fsync(self.d.fileno())
        except (AttributeError, OSError, ValueError):
            if not hasattr(self.d, 'getvalue'):
                raise

    def fileno(self):
        return self.d.fileno()

    def close(self):
        self.d.close()
        self.b.close()


def replay(view):
    """Finish what HFS has in its journal, as the kernel does at mount (bsd/vfs/vfs_journal.c replay_journal). Pages change in memory only."""
    view.seek(1024)
    h = view.read(512)
    if not struct.unpack_from('>I', h, 4)[0] & 1 << 13:
        return 0
    bs, block = struct.unpack_from('>I', h, 40)[0], struct.unpack_from('>I', h, 12)[0]
    view.seek(block * bs)
    jib = view.read(52)
    if struct.unpack_from('>I', jib)[0] & 4:                # not made yet: the kernel does it at the first mount
        return 0
    at, size = struct.unpack_from('>QQ', jib, 36)
    view.seek(at)
    jh = bytearray(view.read(512))
    magic, endian, start, end, jsize, blhdr, check, unit, _seq = struct.unpack_from('<IIqqqiiiI', jh)
    if magic != 0x4A4E4C78 or endian != 0x12345678 or jsize != size:
        raise SystemExit('the journal header is damaged')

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

    plain, zero = bytes(jh[:36]) + bytes(4) + bytes(jh[40:44]), 0
    if total(plain) != check & NONE:
        raise SystemExit('the journal header is damaged')
    start, end = (unit if x == size else x for x in (start, end))
    if start == end:
        return 0
    pos, last, beyond, writes = start, 0, False, []
    while True:
        beyond = beyond or pos == end
        head, data = ring(pos, blhdr)
        most, n, used, c, _flags = struct.unpack_from('<HHiii', head)
        seq = struct.unpack_from('<I', head, 28)[0]
        if total(head[:8] + bytes(4) + head[12:32]) != c & NONE or (last and seq and seq not in (last, last + 1)) or not 0 < n <= most or (beyond and not seq):
            if beyond:
                break                                       # nothing newer than the header knows
            raise SystemExit('the journal is damaged at %d' % pos)
        last = seq
        for i in range(1, n):
            number, length, want = struct.unpack_from('<qiI', head, 16 + 16 * i)
            bytes_, data = ring(data, length)
            if number != -1:
                if want and total(bytes_) != want:
                    raise SystemExit('a journal entry is damaged')
                writes.append((number * unit, bytes_))
        pos += used
        if pos >= size:
            pos = pos % size + unit
        zero += 1
        if zero > size // unit:
            raise SystemExit('the journal has no end')
    for o, data in writes:
        view.seek(o)
        view.write(data)
    struct.pack_into('<qq', jh, 8, pos, pos)
    struct.pack_into('<i', jh, 36, 0)
    struct.pack_into('<I', jh, 36, total(bytes(jh[:44])))
    view.seek(at)
    view.write(bytes(jh))
    return zero


def open_view(target, writable=False):
    """for card tools: the volume to work on, or None when the card has no HD2DATA.BIN"""
    p = Place(target)
    if not p.exists():
        return None
    v = View(p.base(), p.open(writable))
    if base_ids(hfs.Volume(p.base()))[0] != v.s['base_id']:
        stop('HD2DATA.BIN was made for another ROOTFS.HFS')
    return v


# ---- making it ----
def sealed_paths():
    out = set()
    for n in ('leo_photos_integrity.c', 'leo_photos_sb_seals.inc'):
        with open(W + r'\xnu-hd2\xnu\security' + '\\' + n, encoding='utf-8', errors='replace') as f:
            out |= set(re.findall(r'^\s*\{"(/[^"]+)",0,', f.read(), re.M))
    if len(out) < 20:
        stop('the list of sealed files was not found in the kernel source')
    return sorted(out)


class Zeros:
    """the base, and zeros behind it"""

    def __init__(self, f, size):
        self.f, self.size, self.pos = f, size, 0

    def seek(self, pos):
        self.pos = pos

    def read(self, n):
        out = b''
        if self.pos < self.size:
            self.f.seek(self.pos)
            out = self.f.read(min(n, self.size - self.pos))
        self.pos += n
        return out.ljust(n, b'\0')


def grow(v, more):
    """[(offset, bytes)] that turn the clean base into a larger, journaled volume"""
    bs, old, total = v.bs, v.total_blocks, v.total_blocks + more
    bits = bytearray(v.alloc.read())
    bits += bytes(v.alloc.blocks * bs - len(bits))
    extra = max(0, -(-(-(-total // 8)) // bs) - v.alloc.blocks)
    bits += bytes(extra * bs)
    info, jblocks = old + extra, JOURNAL // bs

    def mark(b, on):
        bits[b >> 3] = bits[b >> 3] | 0x80 >> (b & 7) if on else bits[b >> 3] & ~(0x80 >> (b & 7)) & 255
    assert bits[(old - 1) >> 3] >> (7 - ((old - 1) & 7)) & 1
    mark(old - 1, False)                                    # the alternate header moves to the new end
    taken = list(range(old, info + 1 + jblocks)) + [total - 1]
    for b in taken:
        assert not bits[b >> 3] >> (7 - (b & 7)) & 1
        mark(b, True)
    writes, pos, ext = [], 0, list(v.alloc.extents)
    if extra:
        if ext[-1][0] + ext[-1][1] == old:
            ext[-1] = (ext[-1][0], ext[-1][1] + extra)
        else:
            ext.append((old, extra))
        assert len(ext) <= 8
    for a, n in ext:
        writes.append((a * bs, bytes(bits[pos:pos + n * bs])))
        pos += n * bs
    assert pos == len(bits)
    writes.append((info * bs, struct.pack('>I32sQQ', 1 | 4, b'', (info + 1) * bs, JOURNAL).ljust(bs, b'\0')))
    edit = hfsedit.Edit(v, bits)
    for name, start, n, length in (('.journal', info + 1, jblocks, JOURNAL), ('.journal_info_block', info, 1, bs)):
        edit.add(2, name, None, 0, 0, 0o100400, b'jrnlhfs+' + struct.pack('>H', 0x5000) + bytes(6), (start, n), length)
    writes += edit.tree.writes()
    vh = edit.vh
    struct.pack_into('>I', vh, 4, struct.unpack_from('>I', vh, 4)[0] | 1 << 13)
    vh[8:12] = b'HFSJ'
    struct.pack_into('>I', vh, 12, info)
    struct.pack_into('>II', vh, 44, total, v.free_blocks + more + 1 - len(taken))
    fork = struct.pack('>QII', pos, struct.unpack_from('>I', vh, 120)[0], pos // bs) + b''.join(struct.pack('>II', *e) for e in ext)
    vh[112:192] = fork.ljust(80, b'\0')
    return writes + [(1024, bytes(vh)), (total * bs - 1024, bytes(vh))], total


def verify(vol, base, total):
    """the grown volume, read through the overlay"""
    assert vol.journal() == (True, True) and vol.total_blocks == total
    now, before = vol.records(), base.records()
    root = next(k for k, r in before.items() if r['cnid'] == 2)
    for k, r in before.items():
        assert k == root or now[k]['raw'] == r['raw'], k
    assert len(now) - len(before) == 2
    a, b = hfsedit.check(vol), hfsedit.check(base)
    # a block that only the bitmap of ROOTFS.HFS calls taken stays taken
    assert a['free_in_bitmap'] - a['free_in_header'] == b['free_in_bitmap'] - b['free_in_header'], (a, b)


def create(place, mb, write):
    if place.exists():
        stop('HD2DATA.BIN is already there (see: info, empty, remove)')
    f = place.base()
    v = hfs.Volume(f)
    attributes = struct.unpack_from('>I', v.header, 4)[0]
    if v.sig != b'HX' or v.journal() != (False, True) or not attributes & 0x100 or v.bs % PG:
        stop('ROOTFS.HFS is not the expected kind of volume')
    if place.kind == 'drive' and b'nothing put back' not in v.read_file('/usr/local/libexec/leo-wifi-dhcp'):
        stop('leo-wifi-dhcp on this card would put the old settings of HD2SAVE.BIN back at every start; install the one of cydia\\out\\daemon first')
    size = min(mb << 20, (place.free() - KEEP_FREE) >> 20 << 20)
    if size < 256 << 20:
        stop('only %d MB of the card are free; 500 MB stay free, and it needs at least 256 MB' % (place.free() >> 20))
    per, base_pages = v.bs // PG, v.total_blocks * v.bs // PG
    file_pages = size // PG
    # room for: what is free now, the new space, and pages of the base that are rewritten
    more = max(0, int(file_pages * 0.85) - v.free_blocks * per) // per
    if more * v.bs < JOURNAL + (16 << 20):
        stop('%d MB are too few beside the %d MB that ROOTFS.HFS has free already' % (size >> 20, v.free_blocks * v.bs >> 20))
    writes, total = grow(v, more)
    volume_pages, guards = total * per, []
    for path in sealed_paths():
        try:
            rec = v.lookup(path)
        except FileNotFoundError:
            continue
        for fork in (v.data_fork(rec), hfs.Fork(v, rec['raw'][168:248], rec['cnid'], 0xFF)):
            guards += [(a * per, n * per) for a, n in fork.extents]
    joined = []
    for a, n in sorted(guards):
        if joined and joined[-1][0] + joined[-1][1] == a:
            joined[-1][1] += n
        else:
            joined.append([a, n])
    guard = b''.join(struct.pack('<II', *g) for g in joined)
    assert 0 < len(joined) <= 2048
    pages, zeros = {}, Zeros(f, base_pages * PG)
    for o, data in writes:
        for k in range(o // PG, (o + len(data) - 1) // PG + 1):
            if k not in pages:
                zeros.seek(k * PG)
                pages[k] = bytearray(zeros.read(PG))
            lo, hi = max(o, k * PG), min(o + len(data), (k + 1) * PG)
            pages[k][lo - k * PG:hi - k * PG] = data[lo - o:hi - o]
    for k in list(pages):                                   # what is not different needs no place
        zeros.seek(k * PG)
        if zeros.read(PG) == pages[k]:
            del pages[k]
    order, chunks = sorted(pages), -(-volume_pages // ENT)
    pristine_start = 3 + 2 * chunks
    guard_start = pristine_start + -(-len(order) // (PG // 12))
    data_start = guard_start + -(-len(joined) // 512)
    ident, catalog = base_ids(v)
    nonce = os.urandom(16)
    s = dict(magic=MAGIC, version=1, bytes=PG, generation=1, nonce=nonce, file_pages=file_pages, base_pages=base_pages, volume_pages=volume_pages, chunks=chunks,
             map_start=3, data_start=data_start, slots=file_pages - data_start, flags=0, base_id=ident, pristine_start=pristine_start,
             pristine_count=len(order), guard_start=guard_start, guard_count=len(joined), guard_crc=crc(guard), place_crc=0)
    out, present, table = [], bytearray(512), {}
    for slot, k in enumerate(order):
        table[k] = (slot + 1, crc(bytes(pages[k])))
        out.append((data_start + slot, bytes(pages[k])))
    for i in sorted({k // ENT for k in order}):
        present[i >> 3] |= 1 << (i & 7)
        out.append((3 + 2 * i, chunk_page(i, 1, nonce, [table.get(k, (0, 0)) for k in range(i * ENT, (i + 1) * ENT)])))
    rows = [struct.pack('<III', k, i, table[k][1]) for i, k in enumerate(order)]
    for i in range(0, len(rows), PG // 12):                 # 341 to a page, 4 bytes stay free
        out.append((pristine_start + i // (PG // 12), b''.join(rows[i:i + PG // 12]).ljust(PG, b'\0')))
    for i in range(0, len(guard), PG):
        out.append((guard_start + i // PG, guard[i:i + PG].ljust(PG, b'\0')))
    out.append((2, control_sector(nonce, 0, 0).ljust(PG, b'\0')))

    def supers():
        return [(i, super_page(s, bytes(512), present, catalog)) for i in (1, 0)]

    class Planned:
        def __init__(self):
            self.p = dict(out + supers())

        def seek(self, pos):
            self.pos = pos

        def read(self, n):
            return b''.join(self.p.get(self.pos // PG + i, bytes(PG)) for i in range(n // PG))
    view = View(f, Planned())
    verify(hfs.Volume(view), v, total)
    for path in ('/System/Library/CoreServices/SystemVersion.plist', '/usr/lib/dyld'):
        assert hfs.Volume(view).read_file(path) == v.read_file(path)
    print('HD2DATA.BIN %d MB: the phone sees a volume of %d MB with %d MB free (now %d MB with %d MB free)' % (
        size >> 20, total * v.bs >> 20, struct.unpack_from('>I', dict(writes)[1024], 48)[0] * v.bs >> 20, v.total_blocks * v.bs >> 20, v.free_blocks * v.bs >> 20))
    print('%d pages to begin with, %d pieces of sealed files protected, %d slots; card keeps %d MB free' % (len(order), len(joined), s['slots'], (place.free() - size) >> 20))
    print('PLAN OK')
    if not write:
        return
    if place.kind == 'image':
        import rootfs_patch
        if rootfs_patch.qemu_running():
            stop('quit the emulator first')
        Fat(place.t, True).create(size)
    else:
        with open(place.data, 'xb') as d:
            d.truncate(size)
            d.flush()
            os.fsync(d.fileno())
    try:
        runs = place.runs()
        if len(runs) > 64:
            raise SystemExit('the card is too fragmented: %d pieces, at most 64' % len(runs))
        s['place_crc'] = place_crc(runs)
        with place_file(place) as d:
            for part in (sorted(out), supers()):            # the superblocks last
                for n, data in part:
                    d.seek(n * PG)
                    d.write(data)
                d.flush()
                os.fsync(d.fileno())
    except BaseException:
        if place.kind != 'image':
            os.remove(place.data)                           # only the file made a moment ago
        raise
    view = View(place.base(), place.open())
    verify(hfs.Volume(view), v, total)
    view.close()
    print('WRITTEN AND READ BACK OK, in %d piece(s)%s' % (len(runs), '' if runs else ' (plain folder: the phone would refuse it)'))


class place_file:
    def __init__(self, place):
        self.f = place.open(True)

    def __enter__(self):
        return self.f

    def __exit__(self, *_a):
        self.f.close()


def media_files(vol):
    """how many pictures and videos the phone holds: every file under Media/DCIM and Media/Photos; under Media/PhotoData only files that are
    pictures by their name (photo streams, synced albums), not the library, which an empty phone has too"""
    recs = vol.records()
    under = {}
    for (parent, name), r in recs.items():
        under.setdefault(parent, []).append((name, r))
    count = 0
    for folder in ('DCIM', 'Photos', 'PhotoData'):
        try:
            todo = [vol.lookup('/private/var/mobile/Media/' + folder)]
        except (FileNotFoundError, KeyError):
            continue
        while todo:
            for name, r in under.get(todo.pop()['cnid'], ()):
                if r['type'] == 1:
                    todo.append(r)
                elif r['type'] == 2 and (folder != 'PhotoData' or name.lower().endswith(('.jpg', '.jpeg', '.png', '.tif', '.tiff', '.gif', '.mov', '.mp4', '.m4v'))):
                    count += 1
    return count


def main():
    a = sys.argv[1:]
    if len(a) < 2 or a[0] not in ('create', 'info', 'check', 'off-once', 'empty', 'adopt', 'remove'):
        sys.exit(__doc__)
    cmd, place, write = a[0], Place(a[1]), '--write' in a
    if cmd == 'create':
        return create(place, int(a[a.index('--mb') + 1]) if '--mb' in a else 1024, write)
    if not place.exists():
        stop('no HD2DATA.BIN there')
    v = View(place.base(), place.open(), journal=False)
    s, runs = v.s, place.runs()
    ident, catalog = base_ids(hfs.Volume(place.base()))
    c = v.page(2)[:512]
    ctl = struct.unpack_from('<4I', c) if crc(c[:508]) == struct.unpack_from('<I', c, 508)[0] else None
    if cmd in ('info', 'check'):
        print('generation %d, %d of %d pages used, volume %d MB, file %d MB in %d piece(s)' % (
            s['generation'], len(v.map), s['slots'], v.size >> 20, s['file_pages'] * PG >> 20, len(runs)))
        print('starts that did not settle: %s, request: %s' % ((ctl[2], ctl[3]) if ctl else ('?', '?')))
        print('ROOTFS.HFS: %s' % ('the one it was made for' if (ident, catalog) == (s['base_id'], v.catalog) else 'CHANGED since: start it empty after making it again (remove, create)'))
        print('place on the card: %s' % ('as noted' if place_crc(runs) == s['place_crc'] else 'MOVED, needs: adopt'))
    if cmd == 'check':
        bad = [k for k, (slot, want) in v.map.items() if crc(v.page(s['data_start'] + slot)) != want]
        slots = [slot for slot, _c in v.map.values()]
        sealed = [k for k in v.map if any(g <= k < g + n for g, n in v.guards)]
        print('%d pages read, %d damaged, %d slots used twice, %d pages of sealed files' % (len(v.map), len(bad), len(slots) - len(set(slots)), len(sealed)))
        v.replayed = replay(v)
        vol = hfs.Volume(v)
        print('journal entries not yet played back: %d; files and folders: %d; free: %d MB' % (v.replayed, len(vol.records()), vol.free_blocks * vol.bs >> 20))
        sys.exit(1 if bad or sealed or len(slots) != len(set(slots)) else 0)
    if cmd in ('info', 'check'):
        return
    print('PLAN: %s' % cmd)
    if cmd in ('remove', 'empty') and '--saved' in a:       # photos.py compares the zip with the card itself, now; only its OK counts
        name = (a[a.index('--saved') + 1:] or [''])[0]
        if not os.path.isfile(name):
            stop('--saved needs the zip that photos.py save made')
        import subprocess
        r = subprocess.run([sys.executable, '-B', W + r'\photovol\photos.py', 'check', a[1], os.path.abspath(name)], capture_output=True, text=True, errors='replace', creationflags=0x08000000)
        print(r.stdout.strip())
        if r.returncode or not r.stdout.strip() or not r.stdout.strip().splitlines()[-1].startswith('OK: all '):
            stop('the zip does not hold everything: ' + r.stderr.strip()[-400:])
    elif cmd in ('remove', 'empty') and '--lose-photos' not in a:
        try:                                               # what the phone keeps in Media/DCIM would be gone
            replay(v)
            pictures = media_files(hfs.Volume(v))
        except SystemExit:
            raise
        except Exception as e:
            stop('cannot see whether there are photos in it (%s: %s); save them first (photovol\\photos.py save), then --saved FILE.zip. --lose-photos goes on without' % (type(e).__name__, e))
        if pictures:
            stop('%d photos or videos are in it; save them first (photovol\\photos.py save), then --saved FILE.zip. --lose-photos goes on without' % pictures)
    if not write:
        return
    v.close()
    if cmd == 'remove':
        if place.kind == 'image':
            stop('not made for an image; start it empty instead')
        os.remove(place.data)
    else:
        with place_file(place) as d:
            if cmd == 'adopt':
                s['generation'] += 1
                s['place_crc'] = place_crc(runs)
                d.seek((s['generation'] & 1) * PG)
                d.write(super_page(s, v.home, v.present, v.catalog))
            else:
                d.seek(2 * PG)
                d.write(control_sector(s['nonce'], 0, 1 if cmd == 'off-once' else 2))
            d.flush()
            os.fsync(d.fileno())
    print('DONE')


if __name__ == '__main__':
    main()
