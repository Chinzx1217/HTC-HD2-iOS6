"""card_daemon.py TARGET [--write]   the common leo-wifi-dhcp (cell\\calls\\daemon\\make.py) over any known one. FIRST of the steps that belong to it.
It holds: brightness (F2), start and status bar of mobile data, start of leo-xtra, start of leo-phone, photo refresh. Each does nothing until its own program and
kernel are there. TARGET = the mounted card like G:, or a bare ROOTFS.HFS.  Without --write: plan and check only.
On a drive --write needs HD2_UNDO=FILE, a new file; tools\\undo.py puts the old bytes back (before anything else is written to the card).
With HD2DATA.BIN on the card: card\\into_storage.py."""
import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import steps as s  # noqa: E402

KNOWN = {'67b399d18130', '9b5a907c8727', '3a47db6b68dd', '503d27e0fd6b', '721c446f7308', 'cdec27a23d3d', '47b9fb629be6',      # B12 check, B, C, D, E, F, G
         'b8dc9a1e97fb', 'e7fa8de29009', 'fd986846165c',                                             # F2 of the morning, F2, that of the morning + mobile data
         'd736c55d6986'}                                                                             # the common one before calendar and photos


def plan(c, _args):
    new, have = s.ours(r'daemon\leo-wifi-dhcp'), c.v.read_file(s.DAEMON)
    if have == new:
        return None
    if have == s.ours(s.EARLY):
        s.stop('the common daemon with the early run is there; its switch: card_early.py --off')
    now = s.sha(have)[:12]
    if now not in KNOWN:
        s.stop('the daemon %s on the card is not one that is known here' % now)
    c.put(s.DAEMON, new)
    return 'daemon %s becomes %s' % (now, s.sha(new)[:12])


s.run(__doc__, plan)
