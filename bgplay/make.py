"""make.py   switches\\nowplaying\\src\\music.m + edits.py -> src\\music.m -> out\\Music~iphone   (music\\build_music.py builds; nothing is written elsewhere)"""
import ctypes
import hashlib
import sys
from pathlib import Path

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x4000)
sys.dont_write_bytecode = True
H = Path(__file__).resolve().parent
W = H.parent
sys.path[:0] = [str(H), str(W / 'music')]
import edits  # noqa: E402
import build_music as bm  # noqa: E402

t = (W / 'switches/nowplaying/src/music.m').read_bytes().decode('utf-8').replace('\r\n', '\n')
(H / 'src').mkdir(exist_ok=True)
(H / 'src/music.m').write_bytes(edits.apply(t).encode('utf-8'))
bm.HERE = H
bm.build('music.m', 'Music~iphone', 106496, 'org.htcleo.music')
print(hashlib.sha256((H / 'out/Music~iphone').read_bytes()).hexdigest())
