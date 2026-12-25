"""card_thumbs.py TARGET [--write]    TARGET = the mounted card, a ROOTFS.HFS (plan only), or the emulator's card image
Replaces /usr/lib/leo-gl (library bb7dd817, the one that draws lines) by the one that draws thumbnails too. Any other library there: nothing is written.
It draws them only with leo_thumbs=1 in the first 255 characters of the kernel's boot arguments; without the word it works as the old one.
Without --write everything is only planned and checked. On a card --write needs HD2_UNDO=FILE (a new file);
gpu-speed's way back: tools\\undo.py FILE ROOTFS.HFS --write. The writer is the one of gpu-speed\\gl\\tools\\card_lines.py."""
import os
import sys

NEW = '18ab972379b5bb3d2e73ed1ada8b6c94d202effff972f9e868bfc51d83ce01db'
OLD = 'bb7dd81770c163fa8fe943d59dfc13d507e4a3d3c4d7caec69c854e6c295f7aa'
sys.dont_write_bytecode = True
C = os.path.dirname(os.path.abspath(__file__))
path = os.path.dirname(os.path.dirname(C)) + r'\gpu-speed\gl\tools\card_lines.py'
if len(sys.argv) < 2 or set(sys.argv[2:]) - {'--write'}:
    sys.exit(__doc__)
with open(path, encoding='utf-8') as f:
    text = f.read()
for a, b in (("NEW = '%s'" % OLD, 'NEW = %r' % NEW), ("OLD = '5004b6acdc7a4758ff9b3ab0985d3f385f7afc6bfd4ca7bcec774157943466d9'", 'OLD = %r' % OLD),
             (r"engine = HERE + r'\out\ios\GLEngine-PHONE-AFTER-CLEAN-TRACE'", 'engine = %r' % (C + r'\out\leo-gl'))):
    assert text.count(a) == 1, a
    text = text.replace(a, b)
exec(compile(text, path, 'exec'), {'__file__': path, '__name__': '__main__'})
