"""emu_card.py [--old]   cydia\\out\\emu\\needle-sd.qcow2: a copy of reader4-sd.qcow2 (only read) with card_needle.py in its storage. For the emulator."""
import os
import sys

sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(H))
sys.path[:0] = [H, W + r'\cydia\tools']
import emu_cydia as e  # noqa: E402
import bt_emu  # noqa: E402
import card_needle  # noqa: E402
from grow import Grow, check  # noqa: E402

u, P = e.start(e.OUT + r'\reader4-sd.qcow2')
v = P.open_view(e.RAW, True)
c = Grow(v)
for f in ('/System/Library/LaunchDaemons/com.apple.locationd.plist', '/Applications/Compass.app/Compass', card_needle.SETTINGS):
    print('there' if c.look(f) else 'NOT THERE', f)
say = card_needle.plan(c, sys.argv[1:])
print(say)
if say:
    c.finish()
    print('checked, %d records' % check(c, c.plan()))
    c.commit(v)
    v.flush()
v.close()
c = Grow(P.open_view(e.RAW))
print('second run:', card_needle.plan(c, sys.argv[1:]))
out = e.OUT + r'\needle-sd.qcow2'
bt_emu.qcow2(out, e.RAW, u.changed(), u.card.size)
print(out, os.path.getsize(out))