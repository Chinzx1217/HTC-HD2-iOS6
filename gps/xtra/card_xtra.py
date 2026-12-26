"""card_xtra.py TARGET [--write]   /usr/sbin/leo-xtra onto the card: brings the orbit data of the GPS satellites to the receiver. One new file (16 KB),
nothing that is there is changed; so it goes with any page (3638F160, common2) and with or without the early run.
It is started by the common daemon that is on the card since 25 Dec (it names this file). It does nothing, and ends at once, unless the kernel's
line says leo_gps=5 instead of leo_gps=1; and it asks for the file only while an app uses the receiver (gps\\keys\\card_gps.py too) and Wi-Fi is on.
SENT, only then: GET /xtra.bin to Qualcomm's public servers, User-Agent curl. No name, number, address or place of the phone in it.
TARGET = the mounted card like G:, or a bare ROOTFS.HFS.  Without --write: plan and check only.
On a drive --write needs HD2_UNDO=FILE, a new file; tools\\undo.py puts the old bytes back (before anything else is written to the card).
With HD2DATA.BIN on the card: cell\\calls\\card\\into_storage.py run THIS TARGET [--write], and its undo."""
import ctypes
import os
import sys

sys.dont_write_bytecode = True
X = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(X))
sys.path.insert(0, W + r'\cell\calls\ios')
import steps as s  # noqa: E402

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x20)
PATH = '/usr/sbin/leo-xtra'
BUILT = '30b4448649065f7dc6901cf9431f14d9575c7e52ad015ce767f79c4ab99ef90e'       # gps\xtra\make.py, 25 Dec; tested on the PC only


def plan(c, _args):
    with open(X + r'\out\leo-xtra', 'rb') as f:
        new = f.read()
    if s.sha(new) != BUILT:
        s.stop('leo-xtra is not the file that was tested')
    if not c.look(s.DAEMON) or PATH.encode() not in c.v.read_file(s.DAEMON):
        s.stop('the daemon on this card does not start leo-xtra: cell\\calls\\ios\\card_daemon.py first')
    if c.look(PATH):
        if c.v.read_file(PATH) == new:
            return None
        s.stop(PATH + ' is on the card in another version')
    c.file(PATH, new, 0, 0, 0o755)
    return 'orbit data program %s, new' % BUILT[:8].upper()


s.run(__doc__, plan)
