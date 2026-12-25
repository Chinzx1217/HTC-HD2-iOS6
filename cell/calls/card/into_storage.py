"""into_storage.py run SCRIPT.py TARGET [words]          an ordinary card script on a card that has HD2DATA.BIN: everything goes into HD2DATA.BIN,
                                                       ROOTFS.HFS is only read. The work is done by storage2\\through.py.
into_storage.py undo FILE TARGET [--write]            the last such change back, byte for byte. Only as long as nothing else has written to
                                                       HD2DATA.BIN: neither the phone nor a card tool. Otherwise refused, nothing written.
TARGET = the mounted card like G:, or a ROOTFS.HFS with HD2DATA.BIN beside it (tests). SCRIPT gets TARGET as the path of ROOTFS.HFS.
run with --write needs HD2_UNDO=FILE, a new file. On top of through.py: the undo file, 8192 places must stay free in HD2DATA.BIN (as photos.py),
and ROOTFS.HFS cannot be opened for writing by anything in this process. Files that the kernel seals are refused: they need the long way,
see NOTES-CARD.txt. HD2DATA.BIN is never made, emptied or deleted here."""
import ctypes
import os
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path[:0] = [W + r'\storage2', W + r'\tools']
import through as T  # noqa: E402
import undo as U  # noqa: E402

P, rp = T.P, T.rp
LEAVE = 8192


def stop(text):
    sys.exit('STOP: %s; nothing written' % text)


def watch(event, args):
    if event == 'open' and isinstance(args[0], str) and os.path.basename(args[0]).upper() == 'ROOTFS.HFS':
        mode, flags = args[1], args[2] or 0
        if mode and set(mode) & set('wax+') or flags & (os.O_WRONLY | os.O_RDWR):
            raise PermissionError('ROOTFS.HFS must not be written while HD2DATA.BIN is there')


def image_of(target):
    t = target.rstrip('\\')
    t = t + r'\ios6\ROOTFS.HFS' if len(t) == 2 else os.path.abspath(t)
    if os.path.basename(t).upper() != 'ROOTFS.HFS':
        stop('TARGET is a drive or a ROOTFS.HFS')
    if '\\RUN55\\' in t.upper():
        stop('RUN55 is read-only')
    if not os.path.isfile(os.path.dirname(t) + r'\HD2DATA.BIN'):
        stop('no HD2DATA.BIN there: use the script itself')
    return t


def place_of(image):
    return P.Place(image[:2] if image[1:].lower() == r':\ios6\rootfs.hfs' else os.path.dirname(image))


def run(script, image, words):
    name = os.environ.get('HD2_UNDO')
    if '--write' in words:
        if not name:
            stop('--write needs HD2_UNDO=FILE, a file that does not exist yet')
        if os.path.exists(name):
            stop('HD2_UNDO exists already')
    opened, flushed = P.Place.open, P.View.flush

    def journaled(self, writable=False):
        f = opened(self, writable)
        return U.Journaled(f, name) if writable else f

    def flush(self):
        used = {slot for slot, _c in self.map.values()} | set(range(self.s['pristine_count']))
        if self.new and self.s['slots'] - len(used) - len(self.new) < LEAVE:
            stop('HD2DATA.BIN is too full: %d places free, %d needed, %d must stay' % (self.s['slots'] - len(used), len(self.new), LEAVE))
        flushed(self)
    P.Place.open, P.View.flush = journaled, flush
    code = T.run(os.path.abspath(script), image, words)
    if name and os.path.exists(name) and not os.path.getsize(name):
        os.remove(name)                                      # the script ended before anything was written
    return code


class Old:
    """HD2DATA.BIN with the old bytes laid over it"""

    def __init__(self, f, todo):
        self.f, self.todo, self.pos = f, todo, 0

    def seek(self, pos):
        self.pos = pos

    def read(self, n):
        self.f.seek(self.pos)
        out = bytearray(self.f.read(n))
        for at, _new, old in self.todo:
            lo, hi = max(at, self.pos), min(at + len(old), self.pos + len(out))
            if lo < hi:
                out[lo - self.pos:hi - self.pos] = old[lo - at:hi - at]
        self.pos += len(out)
        return bytes(out)

    def close(self):
        pass


def back(name, image, write):
    todo, place = U.records(name)[::-1], place_of(image)
    if not todo:
        stop('nothing in this undo file')
    d = place.open()
    at, new, _old = todo[0]                                  # written last: the superblock of that change
    now = P.View(place.base(), d, journal=False)
    if at not in (0, P.PG) or at != (now.s['generation'] & 1) * P.PG or U.sha(now.raw) != new:
        stop('HD2DATA.BIN has been written since. Put the old version back with the script itself')
    was = P.View(place.base(), Old(d, todo), journal=False)
    if was.s['nonce'] != now.s['nonce'] or not 0 < now.s['generation'] - was.s['generation'] < 3:       # new blocks first, then the rest: two states
        stop('this undo file belongs to another HD2DATA.BIN')
    if any(P.crc(was.page(was.s['data_start'] + slot)) != want for slot, want in was.map.values()):
        stop('the phone has used HD2DATA.BIN since')
    d.close()
    print('generation %d to %d, every page of it is right' % (now.s['generation'], was.s['generation']))
    U.main(name, place.data, write)


def main():
    a = sys.argv[1:]
    if len(a) >= 3 and a[0] == 'run':
        image = image_of(a[2])
        sys.addaudithook(watch)
        sys.exit(1 if run(a[1], image, a[3:]) else 0)
    if len(a) in (3, 4) and a[0] == 'undo' and a[3:] in ([], ['--write']):
        sys.addaudithook(watch)
        return back(a[1], image_of(a[2]), bool(a[3:]))
    sys.exit(__doc__)


main()
