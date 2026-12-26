r"""card_screen.py G:|ROOTFS.HFS|RAW-CARD.img --kernel ZIMAGE [--write] [--old]
usr\lib\leo-search.dylib -> winkey\screen\out. On the card may be F3CCC140 or EC164C2F. folderkeys\card_folder.py itself with this file.
The kernel must have winkey\screen\apply.py in it, so --kernel is demanded here. --old puts F3CCC140 back.
With HD2DATA.BIN: cell\calls\card\into_storage.py run."""
import os, sys
S = os.path.dirname(os.path.abspath(__file__))
if '--old' not in sys.argv and '--kernel' not in sys.argv:
    sys.exit(__doc__)
F = os.path.dirname(os.path.dirname(S)) + r'\folderkeys\card_folder.py'
t = open(F, encoding='utf-8').read()
for a, b in (("os.path.join(ME, 'made', 'SHA256')", repr(S + r'\out\SHA256')), ("(ME + r'\\made\\leo-search.dylib')", '%r' % ((S + r'\out\leo-search.dylib'),))):
    assert t.count(a) == 1, a
    t = t.replace(a, b)
exec(compile(t, F, 'exec'), {'__name__': '__main__', '__file__': F, '__doc__': __doc__})
