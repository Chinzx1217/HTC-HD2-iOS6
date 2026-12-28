"""The card of an HTC HD2 with iOS 6: find it, look into its system, change it, take the last change back. No window here.

Two kinds of card. With the permanent storage (ios6\\HD2DATA.BIN) every change goes in there, see store.py, and ROOTFS.HFS is only read.
Without it ios6\\ROOTFS.HFS is changed in place: the old bytes go to an undo file first ("broken" in its name until all is written and
read back), so a broken-off writing can be taken back at the next start.
Every change is worked out and checked in memory before the first byte is written.
"""
import contextlib
import ctypes
import glob
import hashlib
import os
import struct
import time
import unicodedata
import zlib

import hfs
import hfs_edit
import store

UNDO = os.environ.get('HD2_UNDO_DIR') or os.path.join(os.environ.get('LOCALAPPDATA') or os.path.expanduser('~'), 'HD2-Songs', 'undo')
HEAD = struct.Struct('<QI32s32s')               # undo record: place, length, SHA-256 of the new bytes, SHA-256 of the old ones; then a CRC-32
                                                # for every 512 new bytes, then the old bytes
PIECE, KEEP_UNDO = 1 << 20, 10
BATCH = 48 << 20                                # with the storage: a new state after about so many bytes
VERSION = '/System/Library/CoreServices/SystemVersion.plist'


class Problem(Exception):
    """word = name of the text to show"""

    def __init__(self, word, *more):
        super().__init__(word, *more)
        self.word, self.more = word, more


# ---- finding it ----

def real_drive(letter):
    """a local drive; not a network one and not a folder shown as a drive (subst), whose device name starts with \\??\\"""
    k = ctypes.windll.kernel32
    if k.GetDriveTypeW(letter + ':\\') not in (2, 3):
        return False
    name = ctypes.create_unicode_buffer(1024)
    return bool(k.QueryDosDeviceW(letter + ':', name, 1024)) and not name.value.startswith('\\??\\')


def find():
    """path of ROOTFS.HFS, or None without a card. HD2_DRIVES=T looks at drive T only (tests)"""
    letters = os.environ.get('HD2_DRIVES') or [c for c in 'DEFGHIJKLMNOPQRSTUVWXYZ' if real_drive(c)]
    found = [d + ':\\ios6\\ROOTFS.HFS' for d in letters if os.path.isfile(d + ':\\ios6\\ROOTFS.HFS')]
    if len(found) > 1:
        raise Problem('two', ' '.join(f[:2] for f in found))
    return found[0] if found else None


def shown(name):
    return unicodedata.normalize('NFC', name).replace(':', '/')


def pc_name(name, other='file'):
    """a name that Windows takes"""
    return ''.join('_' if ch in '<>:"/\\|?*' or ch < ' ' else ch for ch in shown(name)).rstrip(' .') or other


def save_new(folder, name, data):
    """nothing on the PC is overwritten; returns the name of the file"""
    stem, ext = os.path.splitext(name)
    i = 1
    while True:
        name = stem + (' (%d)' % i if i > 1 else '') + ext
        try:
            s = open(os.path.join(folder, name), 'xb')
            break
        except FileExistsError:
            i += 1
    try:
        with s:
            s.write(data)
    except OSError:                             # the PC's disk is full: no half file stays behind
        os.remove(os.path.join(folder, name))
        raise
    return name


def keep(v):
    return v.total_blocks // 20 + 64            # iOS calls the volume full below this


def begin(f):
    """an empty change of this system, or a Problem when it is not one that this program knows"""
    try:
        c = hfs_edit.Changes(f)
        if b'<string>10B500</string>' not in c.v.read_file(VERSION):
            raise Problem('unknown')
    except (hfs_edit.Refused, ValueError, LookupError, FileNotFoundError, NotADirectoryError, IsADirectoryError, struct.error):
        raise Problem('unknown')
    return c


def sha(b):
    return hashlib.sha256(b).digest()


def sums(b):
    return b''.join(struct.pack('<I', zlib.crc32(b[k:k + 512])) for k in range(0, len(b), 512))


def sync(f):
    f.flush()
    os.fsync(f.fileno())


def undo_files(kind):
    return sorted(glob.glob(os.path.join(glob.escape(UNDO), 'undo-*' + kind)))


class Card:
    def __init__(self, image):
        self.image = image
        self.data = os.path.join(os.path.dirname(image), 'HD2DATA.BIN')
        self.off = os.path.exists(os.path.join(os.path.dirname(image), 'NOSTORE'))      # the phone would not look at the storage

    # ---- the files; the tests with a card image put their own in place ----

    @property
    def storage(self):
        return os.path.exists(self.data)

    def open_base(self):
        return open(self.image, 'rb')

    def open_data(self, writable=False):
        return open(self.data, 'r+b' if writable else 'rb', buffering=0 if writable else -1)

    def length(self):
        return os.path.getsize(self.data)

    def sync(self, f):
        f.flush()
        os.fsync(f.fileno())

    def direct(self):
        return store.Direct(self.data)

    def place(self):
        """checksum of where the storage lies on the card, as the phone compares it"""
        runs = store.retrieval(self.data)
        if runs is None:                        # a folder on the PC (tests)
            return None
        if len(runs) > 64:
            raise Problem('pieces')
        return store.place_crc(runs)

    def serial(self):
        """the number that Windows gives the card when it is formatted; it stands in the name of every undo file, so that it is used for this card only"""
        n = ctypes.c_uint32()
        drive = os.path.splitdrive(os.path.abspath(self.image))[0] + '\\'
        if not ctypes.windll.kernel32.GetVolumeInformationW(ctypes.c_wchar_p(drive), None, 0, ctypes.byref(n), None, None, None, 0):
            raise OSError('no volume number')
        return '%08X' % n.value

    # ---- looking ----

    @contextlib.contextmanager
    def system(self, writable=False, journal=True):
        """the system as the phone sees it, to read from; a store.View with the storage"""
        base = self.open_base()
        try:
            if not self.storage:
                yield base
                return
            data = self.open_data(writable)
            try:
                view = store.View(base, data, journal)
                if store.base_id(base) != view.s['base_id']:
                    raise Problem('other_base')
                if view.control()[1] == 2:
                    raise Problem('emptying')
                yield view
            except store.Damaged:
                raise Problem('damaged')
            finally:
                data.close()
        finally:
            base.close()

    def room(self, f, v):
        """bytes that can be added"""
        free = max(v.free_blocks - keep(v), 0) * v.bs
        if self.storage:
            free = min(free, max(f.places() + len(stale(f, v, v.alloc.read())) - 512, 0) * store.PG)
        return free

    @contextlib.contextmanager
    def reading(self):
        """(file, hfs.Volume)"""
        with self.system() as f:
            yield f, begin(f).v

    # ---- changing ----

    def change(self, batches, step=lambda *_: None):
        """batches = [(weight, work)]: work(c) puts its changes into the hfs_edit.Changes c. With the storage every batch becomes a state of
        its own, without it all of them are one change. Broken off between two batches, the first ones are on the card, complete"""
        total = sum(w for w, _work in batches) or 1
        if self.storage:
            return self._into_storage(batches, total, step)
        with self.open_base() as f:
            c = begin(f)
            for _w, work in batches:
                work(c)
            if c.made or c.gone:
                self._finish(c)
                self._in_place(c, step)

    @staticmethod
    def _finish(c):
        c.finish()
        hfs_edit.check(c, c.plan())

    def _into_storage(self, batches, total, step):
        place, size, name, done = self.place(), self.length(), None, 0
        with self.system(True) as view:
            view.sound(size)
            c = begin(view)
            old = stale(view, c.v, c.v.alloc.read())
            if old and (view.places() << 12) < c.v.free_blocks * c.v.bs:        # room that the phone does not use any more
                store.read_back(self._commit(view, old, place), self._reader())
                self._forget()
            start, view.pinned = store.undo_head(view), {slot for slot, _c in view.map.values()}
            for weight, work in batches:
                c = begin(view)
                work(c)
                if c.made or c.gone:
                    self._finish(c)
                    if not name:
                        name = self._undo_name() + '.store'
                        self._forget()
                        with open(name, 'xb') as log:
                            log.write(start)
                            sync(log)
                    try:
                        for at, new in c.fresh + c.writes:
                            view.seek(at)
                            view.write(new)
                    except PermissionError:
                        raise Problem('sealed')

                    def before(state):
                        with open(name, 'ab') as log:
                            log.write(state)
                            sync(log)
                    written = self._commit(view, stale(view, c.v, c.bits), place, lambda k, n: step(done + weight * k / n * 0.8, total), before)
                    store.read_back(written, self._reader(), lambda k, n: step(done + weight * (0.8 + 0.2 * k / n), total))
                done += weight
                step(done, total)
            state = view.state()
        self._after(size, place, state)

    def _after(self, size, place, state):
        """opened again: the file has its old length and place, and holds the state that was written"""
        with self.system(journal=False) as view:
            view.sound(size)
            if self.length() != size or self.place() != place or view.state() != state:
                raise OSError('the storage is not as it was written')

    def _commit(self, view, drop, place, step=lambda *_: None, before=lambda _s: None):
        try:
            return view.commit(drop, step, lambda: self.sync(view.d), before, place)
        except MemoryError:
            raise Problem('full')

    def _reader(self):
        """reads from the card itself where Windows can do that"""
        def read(pos, n):
            r = self.direct()
            try:
                return r.read(pos, n)
            finally:
                r.close()
        return read

    def _undo_name(self):
        os.makedirs(UNDO, exist_ok=True)
        return os.path.join(UNDO, time.strftime('undo-%Y%m%d-%H%M%S-') + '%06d' % (time.perf_counter_ns() // 1000 % 1000000) + '-' + self.serial())

    def _forget(self):
        """only the last change of a storage can be taken back"""
        for n in undo_files('-%s.store' % self.serial()):
            os.remove(n)

    def _in_place(self, c, step):
        """every piece: the old bytes into the undo file first, that file to the disk, then the new bytes"""
        pieces = [(at + k, new[k:k + PIECE]) for at, new in c.fresh + c.writes for k in range(0, len(new), PIECE)]
        name = self._undo_name()
        if self.storage:
            raise Problem('changed')
        with open(name + '.broken', 'xb') as log, open(self.image, 'r+b') as f:
            for k, (at, new) in enumerate(pieces):
                step(k, len(pieces))
                f.seek(at)
                old = f.read(len(new))
                if len(old) != len(new):
                    raise OSError('outside the image')
                if old != new:
                    log.write(HEAD.pack(at, len(old), sha(new), sha(old)) + sums(new) + old)
                    sync(log)
                    f.seek(at)
                    f.write(new)
                    sync(f)
        with open(self.image, 'rb') as f:
            for at, new in pieces:
                f.seek(at)
                if f.read(len(new)) != new:
                    raise OSError('reading back gave other bytes')
            v = hfs.Volume(f)
            hfs_edit.tree_check(v)
            for path, r in c.made.items():
                if r['type'] == 2 and v.read_file(path) != r['data']:
                    raise OSError('a file reads back wrong')
        os.replace(name + '.broken', name + '.bin')
        step(len(pieces), len(pieces))
        for old in undo_files('.bin')[:-KEEP_UNDO]:
            os.remove(old)

    # ---- taking back ----

    def fits(self, name):
        """does this undo file belong to this card as it is now? 'old' = yes, but nothing of the change is on the card. A pulled cable leaves one piece
        half written (some sectors old, some new), at worst with a damaged sector in it"""
        if os.path.splitext(name)[0].rsplit('-', 1)[1] != self.serial():
            return False
        odd = mixed = done = 0
        todo, size = records(name), os.path.getsize(self.image)
        with open(self.image, 'rb') as f:
            for at, new, crcs, old in todo:
                if at + len(old) > size:
                    return False
                f.seek(at)
                have = f.read(len(old))
                if have == old:
                    continue
                if sha(have) == new:
                    done += 1
                elif all(have[k:k + 512] == old[k:k + 512] or struct.pack('<I', zlib.crc32(have[k:k + 512])) == crcs[k >> 7:(k >> 7) + 4]
                         for k in range(0, len(old), 512)):
                    mixed += 1
                else:
                    odd += 1
        if odd > 1 or odd and not done:         # a damaged piece only beside others that are surely ours
            return False
        return True if odd or mixed or done else 'old'

    def broken_here(self):
        """the undo file of a broken-off writing on this very card, or None; one that stopped before the card was changed is removed.
        A storage is never half written"""
        for n in () if self.storage else broken():
            ours = self.fits(n)
            if ours == 'old':
                os.remove(n)
            elif ours:
                return n
        return None

    def last(self):
        files = undo_files('-%s.%s' % (self.serial(), 'store' if self.storage else 'bin'))
        return files[-1] if files else None

    def undo(self, name, step=lambda *_: None):
        if not name:
            raise Problem('undo_none')
        if self.storage:
            with open(name, 'rb') as log:
                old = store.undo_read(log.read())
            if not old:
                raise Problem('undo_bad')
            place, size = self.place(), self.length()
            with self.system(True, journal=False) as view:
                view.sound(size)
                if not store.undo_fits(view, old):
                    raise Problem('undo_other')
                try:
                    written = store.undo(view, old, step, lambda: self.sync(view.d))
                except store.Damaged:
                    raise Problem('undo_other')
                store.read_back(written, self._reader())
                state = view.state()
            self._after(size, place, state)
            os.remove(name)
            return
        if not self.fits(name):
            raise Problem('undo_other')
        todo = records(name)[::-1]
        half = os.path.splitext(name)[0] + '.broken'    # so that it is offered again when this is broken off as well
        if name != half:
            os.replace(name, half)
        with open(self.image, 'r+b') as f:
            for k, (at, _new, _crcs, old) in enumerate(todo):
                step(k, len(todo))
                f.seek(at)
                f.write(old)
                sync(f)
        with open(self.image, 'rb') as f:
            for at, _new, _crcs, old in todo:
                f.seek(at)
                if f.read(len(old)) != old:
                    raise OSError('reading back gave other bytes')
        os.remove(half)
        step(len(todo), len(todo))


def stale(view, v, bits):
    """pages in the storage whose block of the volume is free: nobody reads them again"""
    per = v.bs // store.PG
    return [p for p in view.map if p < v.total_blocks * per and not bits[p // per >> 3] & 0x80 >> (p // per & 7)]


def records(name):
    """[(place, SHA-256 of the new bytes, CRCs of the new bytes, old bytes)]; a record cut off at the end belongs to a write that never began"""
    out = []
    with open(name, 'rb') as log:
        while True:
            head = log.read(HEAD.size)
            if len(head) < HEAD.size:
                return out
            at, n, new, was = HEAD.unpack(head)
            crcs = log.read((n + 511) // 512 * 4)
            old = log.read(n)
            if len(old) < n:
                return out
            if sha(old) != was:
                raise Problem('undo_bad')
            out.append((at, new, crcs, old))


def broken():
    """undo files of writings that did not finish, newest first; those that stopped before the first write are removed"""
    out = []
    for n in undo_files('.broken')[::-1]:
        try:
            if records(n):
                out.append(n)
            else:
                os.remove(n)
        except Problem:                         # not readable: left where it is
            pass
    return out


def packs(items, weight):
    """[[item ...]] of about BATCH bytes each"""
    out, room = [], 0
    for i in items:
        w = weight(i)
        if not out or room + w > BATCH:
            out.append([])
            room = 0
        out[-1].append(i)
        room += w
    return out
