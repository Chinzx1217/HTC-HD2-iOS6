"""card_music.py TARGET [--old] [--write]   the one Music app: Cover Flow on its side, square covers, a cover that turns over (songs, live lyrics), play from the
lock screen (landscape\\out\\Music~iphone, built by landscape\\build.py) in place of the one of 25 Dec (B07423A6). --old puts that one back.
TARGET = the mounted card like G:, or a bare ROOTFS.HFS. With HD2DATA.BIN: cell\\calls\\card\\into_storage.py run card_music.py TARGET."""
import hashlib
import os
import sys

sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(H)
sys.path[:0] = [W + r'\cell\calls\ios', W + r'\music']
import steps as s  # noqa: E402

FILE = '/Applications/Music~iphone.app/Music~iphone'
OLD = W + r'\switches\nowplaying\out\Music~iphone', 'b07423a6e3c2835cb433116dd465214187fa243385fd020d634ff59bf7e004a9'
NEW = H + r'\out\Music~iphone', '8314ed57c3de1e4d2a73a5c0c138482304a5d5ac73162ace8948f3050b533b3b'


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
    on_card = 'b13d99903f66d18623bc3b4526280c5078a5a890278daae368a94ed6b0ffce80'       # written to the phone on 26 Dec, 15:44
    if there not in data.values() and hashlib.sha256(there).hexdigest() != on_card:
        s.stop('the Music app on this card is one I do not know (%s)' % hashlib.sha256(there).hexdigest()[:16])
    c.put(FILE, want)
    return 'Music app of 25 Dec back' if '--old' in args else 'Music app with Cover Flow, %d bytes' % len(want)


if __name__ == '__main__':
    s.run(__doc__, plan, ('--old',))
