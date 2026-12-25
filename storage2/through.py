"""through.py SCRIPT.py TARGET [words ...]     runs an ordinary card script (card_b7.py, card_back.py, card_mic.py ...) on a card that has
the permanent storage HD2DATA.BIN. The script sees the volume as the phone sees it; what it writes goes into the storage as one new
state, complete or not at all. ROOTFS.HFS is only read, so the storage stays valid. Without HD2DATA.BIN: refused, use the script itself.
Files that the kernel seals (SpringBoard, dyld, leo-search.dylib ...) cannot be changed this way: the script ends, nothing is written.
TARGET = the mounted card like G:, or a card image. There is no undo file: put the old version back with the same script."""
import os
import runpy
import struct
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(HERE)
sys.path[:0] = [W + r'\cydia\tools', W + r'\wifi-panel\tools', W + r'\bt-rootfs\tools', W + r'\tools', W + r'\music']
import persist as P  # noqa: E402
import rootfs_patch as rp  # noqa: E402

JOURNALED = 1 << 5                                          # bit 13 of the attributes, in their third byte


class Plain:
    """The storage's volume without the mark "has a journal": the scripts know only the plain ROOTFS.HFS. persist.open_view has
    already played the journal back, so it is empty. Writing puts the mark back."""

    def __init__(self, view, writable):
        self.v, self.pos, self.size, self.writable, self.refused = view, 0, view.size, writable, False
        self.marks = [1024 + 6, view.size - 1024 + 6]
        for at in self.marks:
            view.seek(at)
            assert view.read(1)[0] & JOURNALED, 'the storage has no journal'

    def seek(self, pos, whence=0):
        self.pos = pos if whence == 0 else self.pos + pos if whence == 1 else self.size + pos
        return self.pos

    def tell(self):
        return self.pos

    def turn(self, at, data, on):
        out = bytearray(data)
        for m in self.marks:
            if at <= m < at + len(out):
                out[m - at] = out[m - at] | JOURNALED if on else out[m - at] & ~JOURNALED & 255
        return bytes(out)

    def read(self, n=-1):
        self.v.seek(self.pos)
        d = self.turn(self.pos, self.v.read(self.size - self.pos if n < 0 else n), False)
        self.pos += len(d)
        return d

    def write(self, data):
        self.v.seek(self.pos)
        try:
            self.v.write(self.turn(self.pos, data, True))
        except BaseException:
            self.refused = True
            raise
        self.pos += len(data)
        return len(data)

    def flush(self):
        if self.refused:
            raise SystemExit('refused before; nothing written')
        self.v.flush()

    def fileno(self):
        return self.v.fileno()

    def close(self):
        """like a file, closing writes; but never half of what a script that failed had in mind"""
        if self.v.new and self.writable and not self.refused and sys.exc_info()[0] is None:
            self.v.flush()
        self.v.close()


def open_target(target, inner, writable):
    v = P.open_view(target if inner else target[:2] if target[1:3] == ':\\' and target.lower().endswith(r':\ios6\rootfs.hfs') else os.path.dirname(target), writable)
    if v is None:
        sys.exit('STOP: no HD2DATA.BIN beside this ROOTFS.HFS; use the script itself. Nothing written')
    f = Plain(v, writable)
    return f, f.size


def run(script, target, words):
    keep = rp.open_target, rp.storage_there, sys.argv, os.environ.get('HD2_UNDO')
    rp.open_target, rp.storage_there = open_target, lambda *a: False
    if '--write' in words and not keep[3]:                  # the scripts want a name; nothing is ever written there
        os.environ['HD2_UNDO'] = os.path.join(HERE, 'no-undo-%d' % os.getpid())
    sys.argv = [script, target] + words
    sys.path.insert(0, os.path.dirname(os.path.abspath(script)))
    try:
        runpy.run_path(script, run_name='__main__')
        return 0
    except SystemExit as e:
        if e.code not in (None, 0):
            print(e.code)
        return e.code or 0
    finally:
        rp.open_target, rp.storage_there, sys.argv = keep[:3]
        if keep[3] is None:
            os.environ.pop('HD2_UNDO', None)


if __name__ == '__main__':
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    sys.exit(1 if run(sys.argv[1], sys.argv[2], sys.argv[3:]) else 0)
