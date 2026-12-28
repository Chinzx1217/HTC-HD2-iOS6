"""build.py   src\\leo-respring.m -> out\\leo-respring (/usr/local/libexec/leo-respring). Idle, one core, seconds."""
import ctypes
import hashlib
import sys
from pathlib import Path
ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
D = Path(__file__).resolve().parent
sys.path[:0] = [str(D.parents[2] / 'wifi-panel' / 'tools'), str(D.parents[2] / 'music')]
import build_music as bm  # noqa: E402
bm.HERE = D
bm.build('leo-respring.m', 'leo-respring', 65536, 'org.htcleo.respring')
print(hashlib.sha256((D / 'out' / 'leo-respring').read_bytes()).hexdigest())
