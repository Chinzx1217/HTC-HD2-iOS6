"""test.py   the page's rules (hd2wifi.c) and the daemon's renew edit on this PC, with made-up names. Idle. Writes only next\\out\\test."""
import ctypes
import os
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
N = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W, OUT = os.path.dirname(os.path.dirname(N)), N + r'\out\test'
sys.path.insert(0, N + r'\daemon')
from renew_edits import EDITS  # noqa: E402
os.makedirs(OUT + r'\CommonCrypto', exist_ok=True)
with open(OUT + r'\CommonCrypto\CommonKeyDerivation.h', 'w') as f:      # not what is tested here
    f.write('enum { kCCPBKDF2, kCCPRFHmacAlgSHA1 };\n#define CCKeyDerivationPBKDF(...) (-1)\n')
for name in ('policy.c', 'policy.h', 'daemon.c', 'cf_abi.h'):
    with open(W + r'\hd2-settings\daemon-src\\' + name, encoding='utf-8') as f:
        t = f.read()
    for a, b in EDITS.get(name, ()):
        assert t.count(a) == 1, (name, a)
        t = t.replace(a, b)
    with open(OUT + '\\' + name, 'w', encoding='utf-8', newline='\n') as f:
        f.write(t)
GCC = r'E:\Tools\msys64\ucrt64\bin\gcc.exe'
env = dict(os.environ, PATH=os.path.dirname(GCC) + os.pathsep + os.environ['PATH'])
for exe, files in (('page', [N + r'\test\test_page.c', N + r'\src\hd2wifi.c']), ('renew', [N + r'\test\test_renew.c'])):
    subprocess.run([GCC, '-Wall', '-Wextra', '-Wno-unused-function', '-I', OUT, '-I', N + r'\src', '-o', OUT + '\\' + exe + '.exe'] + files, check=True, env=env)
    subprocess.run([OUT + '\\' + exe + '.exe'], check=True, env=env)
