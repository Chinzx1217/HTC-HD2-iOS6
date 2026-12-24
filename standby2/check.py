"""check.py SCRATCH-DIR   undo round trip and phone compile of the changed files as apply.py would leave them, plus standby's
own PC test on the changed IOS6LeoStandby.h. Reads the tree, writes only into SCRATCH-DIR. Idle priority."""
import ctypes
import os
import re
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.windll.kernel32.GetCurrentProcess(), 0x40)
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
W, out = os.path.dirname(HERE), os.path.abspath(sys.argv[1])
os.makedirs(out, exist_ok=True)
sys.path.insert(0, HERE)
import apply  # noqa: E402

done = b'ios6leo_sb_awake' in open(apply.SB, 'rb').read()
if not done:
    real = {p: open(p, 'rb').read() for p in {e[1] for e in apply.EDITS}}
    texts = apply.build()
    for _, path, old, new in reversed(apply.EDITS):
        eol = b'\r\n' if texts[path].count(b'\r\n') * 2 > texts[path].count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', eol) for x in (new, old))
        assert texts[path].count(a) == 1, (path, old[:60])
        texts[path] = texts[path].replace(a, b)
    assert all(real[p] == t for p, t in texts.items())
    print('undo round trip: OK')
    texts = apply.build()
else:
    texts = {p: open(p, 'rb').read() for p in {e[1] for e in apply.EDITS}}
for p, t in texts.items():
    open(os.path.join(out, os.path.basename(p)), 'wb').write(t)
USB = apply.A + 'IOS6LeoUSBSerial.cpp'
open(os.path.join(out, 'IOS6LeoUSBSerial.cpp'), 'wb').write(open(USB, 'rb').read())

# the compile command of standby\check.py, for these three files
source = open(W + r'\standby\check.py', encoding='utf-8').read()
part = source[source.index("defs = 'KERNEL"):source.index('mock = open(')]
part = re.sub(r"for name in \(.*?\):\n", "for name in ('IOS7LeoHIDTouch.cpp', 'IOS7LeoBacklight.cpp', 'IOS6LeoUSBSerial.cpp'):\n", part, count=1, flags=re.S)
part = part.replace("re.search('Standby|Light|_sb_|_dark|hop', x)", 'True')
X = W + r'\xnu-hd2\xnu'
env = dict(ctypes=ctypes, os=os, re=re, subprocess=subprocess, sys=sys, W=W, X=X, out=out, C=W + r'\standby',
           A=X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform', R=X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO',
           E=X + r'\BUILD\obj\EXPORT_HDRS', CLANG=re.search(r"CLANG = r'(.*?)'", source).group(1))
exec(part, env)
sys.exit('FAILED' if env['failed'] else print('ALL OK'))
