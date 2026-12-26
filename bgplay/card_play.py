"""card_play.py TARGET [--write] [--old]   the Music app that starts playing in the background when play is pressed on the lock screen or in the app
switcher while it is closed (bgplay\\out\\Music~iphone), in place of the one of 25 Dec (switches\\nowplaying\\out, B07423A6). One file, nothing else.
--old puts that one back. TARGET = a ROOTFS.HFS, or the card through cell\\calls\\card\\into_storage.py."""
import os
import sys

sys.dont_write_bytecode = True
S = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(S)
sys.path.insert(0, W + r'\cell\calls\ios')
import steps as s  # noqa: E402

FILE = '/Applications/Music~iphone.app/Music~iphone'
NEW = (S + r'\out\Music~iphone', 'be286cbd108d9b95c0442b5fa9c5c97df973c879eb61567a5b0995a174705cea')
OLD = (W + r'\switches\nowplaying\out\Music~iphone', 'b07423a6e3c2835cb433116dd465214187fa243385fd020d634ff59bf7e004a9')


def plan(c, args):
    want, other = (OLD, NEW) if '--old' in args else (NEW, OLD)
    with open(want[0], 'rb') as f:
        data = f.read()
    if s.sha(data) != want[1]:
        s.stop('the Music program on the PC is not the one that was tested')
    have = s.sha(c.v.read_file(FILE))
    if have == want[1]:
        return None
    if have != other[1]:
        s.stop('the Music program on the card is an unknown one, ' + have[:8])
    c.put(FILE, data)
    return 'Music %s in place of %s' % (want[1][:8], have[:8])


if __name__ == '__main__':
    s.run(__doc__, plan, ('--old',))
