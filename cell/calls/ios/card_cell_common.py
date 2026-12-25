"""card_cell_common.py TARGET [--write]   cell\\ios\\card_cell.py (which stays as it is) on a card that has the common daemon: leo-cell and the page with
"Mobile Data"; the daemon is left alone, it holds that part already. AFTER card_daemon.py. Everything else as in card_cell.py."""
import os
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import steps as s  # noqa: E402

if len(sys.argv) < 2:
    sys.exit(__doc__)
new = {s.sha(s.ours(x))[:12] for x in (s.COMMON, s.EARLY)}
tool = os.path.dirname(s.CALLS) + r'\ios\card_cell.py'
with open(tool, encoding='utf-8') as f:
    text = f.read()
for a, b in ((r" DAEMON: r'\out\daemon\leo-wifi-dhcp',", ''),
             ("DAEMONS = {'67b399d18130', '503d27e0fd6b', '721c446f7308', 'cdec27a23d3d', 'b8dc9a1e97fb'}", 'DAEMONS = %r' % new)):
    assert text.count(a) == 1, a
    text = text.replace(a, b)
exec(compile(text, tool, 'exec'), {'__file__': tool, '__name__': '__main__'})
