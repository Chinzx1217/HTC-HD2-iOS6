"""card_lib.py TARGET [--write] [--remove] [--file PATH]   /usr/lib/leo-camera.dylib into ios6\\ROOTFS.HFS.
This is back-key\\tools\\card_back.py, unchanged but for the name of the file: same plan, same checks, same undo journal (HD2_UNDO).
Without --write it is only planned. --file (test builds) is refused for the phone's card. It does nothing until the kernel runs with leo_camera=1."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
path = W + r'\back-key\tools\card_back.py'
with open(path, encoding='utf-8') as f:
    text = f.read()
for old, new in (("'leo-back.dylib', 'dyld'", "'leo-camera.dylib', 'dyld'"), (r"r'\back-key\out\leo-back.dylib'", r"r'\camera\next\out\leo-camera.dylib'")):
    assert text.count(old) == 1, old
    text = text.replace(old, new)
if len(sys.argv) < 2:
    sys.exit(__doc__)
exec(compile(text, path, 'exec'), {'__name__': '__main__', '__file__': path})
