"""card_player.py TARGET [--old] [--write]   TARGET = the mounted card like G:, a ROOTFS.HFS, or the emulator's card image.
The Music app that tells iOS what it plays and obeys back / play / next of the tray and the lock screen (nowplaying\\out, B07423A6),
in place of the one with the headphone pause (light\\stereo\\music\\out, C52675E9; the new one has that too). --old puts that one back.
Of use together with card_mediaremote.py; without it nothing hears the report and the player is as before.
Without --write: check only. On a card --write needs HD2_UNDO=FILE (new file). Work done by light\\stereo\\card_player.py."""
import os
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(HERE))
PATH = W + r'\light\stereo\card_player.py'
with open(PATH, encoding='utf-8') as f:
    text = f.read()
for old, new in ((r"BEFORE = (W + r'\music\out\Music~iphone', 'fa93b4e4838d0ca3a5185decb21fbd2cfe73b8b6f20f6d89979c59f40ace30b1')",
                  r"BEFORE = (W + r'\light\stereo\music\out\Music~iphone', 'c52675e9d516d64cf4471825e637837a8c69b2892fc27488b4a24dda76b25878')"),
                 (r"PAUSE = (os.path.dirname(os.path.abspath(__file__)) + r'\music\out\Music~iphone', 'c52675e9d516d64cf4471825e637837a8c69b2892fc27488b4a24dda76b25878')",
                  r"PAUSE = (W + r'\switches\nowplaying\out\Music~iphone', 'b07423a6e3c2835cb433116dd465214187fa243385fd020d634ff59bf7e004a9')")):
    assert text.count(old) == 1, 'light\\stereo\\card_player.py has changed: ' + old
    text = text.replace(old, new)
exec(compile(text, PATH, 'exec'), {'__file__': PATH, '__name__': '__main__', '__doc__': __doc__})
