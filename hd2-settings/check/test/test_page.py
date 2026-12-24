"""test_page.py   the page's logic (hd2s_risky.c, hd2s_check.c) on the PC. Run tools\\make_panel.py first. Idle; only check\\out\\test is written."""
import ctypes
import os
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
C = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.dirname(C) + r'\tools')
import buildlock  # noqa: E402
if buildlock.held():
    sys.exit('out\\BUILD.lock is there')
SRC, OUT, GCC = C + r'\made\panel', C + r'\out\test', r'E:\Tools\msys64\ucrt64\bin\gcc.exe'
os.makedirs(OUT, exist_ok=True)
env = dict(os.environ, PATH=os.path.dirname(GCC) + os.pathsep + os.environ['PATH'])
exe = OUT + r'\test_page.exe'
for a in ([GCC, '-std=gnu11', '-O1', '-Wall', '-Wextra', '-static', '-I', SRC, '-I', os.path.dirname(C) + r'\next\daemon-src', '-o', exe, C + r'\test\test_page.c', SRC + r'\hd2s_risky.c', SRC + r'\hd2s_check.c'], [exe]):
    r = subprocess.run(a, env=env, creationflags=0x40 | 0x08000000, capture_output=True, text=True, timeout=300)
    print((r.stderr + r.stdout)[:4000])
    if r.returncode:
        sys.exit(r.returncode)
