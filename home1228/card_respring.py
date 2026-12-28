"""card_respring.py TARGET [--write]   /usr/local/libexec/leo-respring, the wheel while SpringBoard starts again (web's lib5, 28 Dec). One new file, nothing else.
Used by leo-search.dylib from lib5 on; without that library nobody starts it. No way back needed: it lies there unused with an older library.
A real card is refused until IOS_RUN-respring.json beside this file notes the run in iOS (cell\\calls\\ios\\iosrun.py).
Through cell\\calls\\card\\into_storage.py; without --write: plan and check only."""
import os
import sys

sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(H)
sys.path[:0] = [W + r'\cell\calls\ios']
import steps as s  # noqa: E402
import iosrun  # noqa: E402

FILE = '/usr/local/libexec/leo-respring'
NEW = '13d399befcd2894cbad321f5e8e63ca4fe4263eb7ee347ab4c58a36c3875cdff'


def plan(c, _args):
    iosrun.need(s, H + r'\IOS_RUN-respring.json', {'leo-respring': NEW})
    with open(H + r'\lib5\respring\out\leo-respring', 'rb') as f:
        new = f.read()
    if s.sha(new) != NEW:
        s.stop('lib5\\respring\\out is not the file of this step')
    if not c.look(FILE):
        c.file(FILE, new, 0, 0, 0o755)
        return 'leo-respring new, ' + NEW[:8].upper()
    if s.sha(c.v.read_file(FILE)) == NEW:
        return None
    s.stop('another leo-respring is on the card')


if __name__ == '__main__':
    s.run(__doc__, plan)
