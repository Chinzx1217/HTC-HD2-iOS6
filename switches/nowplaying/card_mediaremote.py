"""card_mediaremote.py TARGET [--off] [--write]   TARGET = the mounted card like G:, a card image, or a bare ROOTFS.HFS (plan only).
Lets Apple's own service mediaremoted start on demand: com.apple.mediaremoted.plist moves from LaunchDaemons.disabled to LaunchDaemons;
--off moves it back. It is what tells the tray, the lock screen and MPVolumeView the song, whether it plays, and that the volume can be set
(without it that answer is always no, and Apple hides the knob); it also carries back / play / next to the player.
It runs only while somebody uses it. Without --write everything is planned and checked through an overlay only.
HD2_UNDO=FILE keeps the old bytes, tools\\undo.py puts them back; --write is refused without it. Work done by bt-rootfs\\tools\\card_bt.py, step 3."""
import os
import sys

sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
if len(sys.argv) < 2 or set(sys.argv[2:]) - {'--off', '--write'}:
    sys.exit(__doc__)
if '--write' in sys.argv and not os.environ.get('HD2_UNDO'):
    sys.exit('STOP: set HD2_UNDO=FILE first, so that the change can be undone')
path = W + r'\bt-rootfs\tools\card_bt.py'
with open(path, encoding='utf-8') as f:
    text = f.read()
for old, new in (("PLISTS = ['com.apple.BlueTool.plist', 'com.apple.BTServer.plist']", "PLISTS = ['com.apple.mediaremoted.plist']"),
                 ("'--write' in sys.argv, '--off' in sys.argv", "'--write' in sys.argv, True"),       # True = steps 1 and 2 stay out
                 ('source, target = (DST, SRC) if off else (SRC, DST)', "source, target = (DST, SRC) if '--off' in sys.argv else (SRC, DST)")):
    assert text.count(old) == 1, 'card_bt.py has changed: ' + old
    text = text.replace(old, new)
exec(compile(text, path, 'exec'), {'__file__': path, '__name__': '__main__'})
