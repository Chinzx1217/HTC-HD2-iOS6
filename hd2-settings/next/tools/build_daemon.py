"""build_daemon.py SRC OUT   leo-wifi-dhcp of B7 (trial.c and plain.c in it) from SRC with wifi-panel's build_dhcpd.py, which stays as it is."""
import sys
from pathlib import Path

sys.dont_write_bytecode = True
W = Path(__file__).resolve().parents[3]
tool = W / 'wifi-panel' / 'tools' / 'build_dhcpd.py'
text, line = tool.read_text(encoding='utf-8'), "SRC = wb.PANEL.parent / 'xnu-hd2' / 'tools' / 'leo-wifi-dhcp'"
names = "'save.c', 'helpers.c', 'entry.c'"
src = Path(sys.argv[1]).resolve()
assert text.count(line) == 1 and text.count(names) == 1
text = text.replace(line, 'SRC = Path(%r)' % str(src))
if (src / 'settings.c').exists():
    text = text.replace(names, "'save.c', 'settings.c', 'trial.c', 'plain.c', 'helpers.c', 'entry.c'")
# its limit is the place the file has on the card now; card_b7.py moves it to new blocks (grow.py)
limit = 'LIMIT = 7 * 8192 '
assert text.count(limit) == 1
text = text.replace(limit, 'LIMIT = 9 * 8192 ')
sys.argv = [str(tool), sys.argv[2]]
exec(compile(text, str(tool), 'exec'), {'__file__': str(tool), '__name__': '__main__'})