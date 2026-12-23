"""Undo journal for changes made in place to ROOTFS.HFS on the card.

With HD2_UNDO=FILE in the environment, rootfs_patch.open_target() hands out a file whose
write() first saves the old bytes to FILE (flushed to disk before the image is changed).

  undo.py FILE ROOTFS.HFS            check only
  undo.py FILE ROOTFS.HFS --write    put the old bytes back, newest change first

Record: u64 offset, u32 length, SHA-256 of the new bytes, SHA-256 of the old bytes, the old bytes.
A record cut off at the end of FILE belongs to a write that never started and is ignored."""
import hashlib
import os
import struct
import sys

HEAD = struct.Struct('<QI32s32s')


def sha(b):
    return hashlib.sha256(b).digest()


class Journaled:
    def __init__(self, f, path):
        self.f, self.log = f, open(path, 'ab')

    def write(self, new):
        at = self.f.tell()
        old = self.f.read(len(new))
        assert len(old) == len(new), 'a write may not grow the image'
        if old != new:
            self.log.write(HEAD.pack(at, len(old), sha(new), sha(old)) + old)
            self.log.flush()
            os.fsync(self.log.fileno())
        self.f.seek(at)
        return self.f.write(new)

    def close(self):
        self.log.close()
        self.f.close()

    def __getattr__(self, name):
        return getattr(self.f, name)


def records(path):
    out = []
    with open(path, 'rb') as log:
        while True:
            head = log.read(HEAD.size)
            if len(head) < HEAD.size:
                return out
            at, n, new, was = HEAD.unpack(head)
            old = log.read(n)
            if len(old) < n:
                return out
            assert sha(old) == was, 'the journal is damaged'
            out.append((at, new, old))


def main(path, image, write):
    todo = records(path)[::-1]
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'wifi-panel', 'tools'))
    laid = {}                                   # bytes already put back by newer records
    with open(image, 'r+b' if write else 'rb') as f:
        for at, new, old in todo:
            f.seek(at)
            have = bytearray(f.read(len(old)))
            for i in range(len(have)):
                have[i] = laid.get(at + i, have[i])
            if bytes(have) != old and sha(bytes(have)) != new:
                sys.exit('the image was changed by something else at %d; nothing written' % at)
            if len(old) < 65536:
                laid.update((at + i, c) for i, c in enumerate(old))
        if write:
            for at, _new, old in todo:
                f.seek(at)
                f.write(old)
            f.flush()
            os.fsync(f.fileno())
    print('%d changes %s' % (len(todo), 'undone' if write else 'can be undone'))


if __name__ == '__main__':
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2], '--write' in sys.argv)
