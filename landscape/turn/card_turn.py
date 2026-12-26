"""card_turn.py TARGET [--old] [--write]   /usr/lib/leo-back.dylib that also keeps the picture straight while the screen turns (landscape\\turn\\out), in place
of the one of 25 Dec (back-keyboard\\v2, 9DDFFC22). --old puts that one back. No kernel belongs to it.
TARGET = the mounted card like G:, or a bare ROOTFS.HFS. With HD2DATA.BIN: cell\\calls\\card\\into_storage.py run card_turn.py TARGET."""
import hashlib
import os
import sys

sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(H))
sys.path[:0] = [W + r'\cell\calls\ios', W + r'\music']
import steps as s  # noqa: E402

FILE = '/usr/lib/leo-back.dylib'
OLD = W + r'\winkey\back-keyboard\v2\out\leo-back.dylib', '9ddffc2279973fed5adfbbb2e4ec581c60b6e66eef47920a43b5765e6f80cab3'
NEW = H + r'\out\leo-back.dylib', '90ef6011ef4bbedcaeb983bc4894c77c6951f4d3fed36ff7fc050e73fbb6c353'


def plan(c, args):
    data = {}
    for path, want in (OLD, NEW):
        with open(path, 'rb') as f:
            data[path] = f.read()
        if hashlib.sha256(data[path]).hexdigest() != want:
            s.stop(path + ' is not the tested file')
    want = data[OLD[0] if '--old' in args else NEW[0]]
    there = c.v.read_file(FILE)
    if there == want:
        return None
    if there not in data.values():
        s.stop('leo-back.dylib on this card is one I do not know (%s)' % hashlib.sha256(there).hexdigest()[:16])
    c.put(FILE, want)
    return 'back key library ' + ('of 25 Dec' if '--old' in args else 'with the straight turn')


if __name__ == '__main__':
    s.run(__doc__, plan, ('--old',))
