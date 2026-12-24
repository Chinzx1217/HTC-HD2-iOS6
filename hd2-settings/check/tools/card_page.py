"""card_page.py TARGET [--write]   the settings page "HTC HD2" with "Hardware Check" and the risky switches that are remembered only through a normal
shutdown, and its leo-wifi-dhcp, on a card that has our page and daemon.
TARGET = the mounted card like G:, the emulator's card image, or a bare ROOTFS.HFS.  Without --write: plan and check only.
Changes the page's program and texts in /System/Library/PreferenceBundles/HD2Settings.bundle and /usr/local/libexec/leo-wifi-dhcp (both may move to
new blocks, grow.py). Goes over every page since B7. Refused when leo-wifi-dhcp on the card is not one of ours (next, b8, mem, b11) nor this one.
Page and daemon belong together: always both. Works with every kernel since B7; without kern.leocheck the parts that need it say so.
On a drive --write needs HD2_UNDO=FILE, a new file: the old bytes go there, tools\\undo.py puts them back (before anything
else is written to the card). Everything written is read back. Never writes while HD2DATA.BIN is there.
The work is done by b8\\tools\\card_calibrate.py, which stays as it is, with the files of check\\out."""
import sys
from pathlib import Path

sys.dont_write_bytecode = True
if len(sys.argv) < 2 or set(sys.argv[2:]) - {'--write'}:
    sys.exit(__doc__)
M = Path(__file__).resolve().parents[1]
H = M.parent
tool = H / 'b8' / 'tools' / 'card_calibrate.py'
text = tool.read_text(encoding='utf-8')
for a, b in (("OUT = B8 + r'\\out'\n", 'OUT = %r\n' % str(M / 'out')),
             ("for x in (N, B8)]", "for x in (N, B8, %r, %r, %r)]" % (str(H / 'mem'), str(H / 'b11'), str(M))),
             ("    c.finish()\n", "    c.put(DAEMON, read(OUT + r'\\daemon\\leo-wifi-dhcp'))\n    c.finish()\n")):
    assert text.count(a) == 1, a
    text = text.replace(a, b)
exec(compile(text, str(tool), 'exec'), {'__file__': str(tool), '__name__': '__main__'})
