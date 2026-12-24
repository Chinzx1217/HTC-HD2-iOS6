"""check.py NEW-SCRATCH-DIR   undo round trip, phone compile of the five changed files, and a PC test of the real
IOS6LeoKeyLight.h on a virtual clock with a 1024 Hz timer. Writes only into SCRATCH-DIR (must not exist). Idle priority."""
import ctypes
import os
import re
import shlex
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.windll.kernel32.GetCurrentProcess(), 0x40)
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
W, out = os.path.dirname(HERE), os.path.abspath(sys.argv[1])
os.makedirs(out)                                    # never somebody else's folder
sys.path.insert(0, HERE)
import apply  # noqa: E402

texts = apply.build()
for path, old, new in reversed(apply.EDITS):
    eol = b'\r\n' if texts[path].count(b'\r\n') * 2 > texts[path].count(b'\n') else b'\n'
    a, b = (x.encode().replace(b'\n', eol) for x in (new, old))
    assert texts[path].count(a) == 1, (path, old[:60])
    texts[path] = texts[path].replace(a, b)
assert all(open(p, 'rb').read() == t for p, t in texts.items())
print('undo round trip: OK')
subprocess.run([sys.executable, '-B', HERE + r'\apply.py', 'out', out], check=True)

# the compile commands of hd2-settings\\check.py, for these files
source = open(W + r'\hd2-settings\check.py', encoding='utf-8').read()
part = source[source.index("defs = 'KERNEL"):source.index("sys.exit('FAILED'")]
names = ('IOS6LeoAlerts.cpp', 'IOS7LeoHIDTouch.cpp', 'IOS7LeoBacklight.cpp', 'IOS6LeoUSBSerial.cpp', 'kern_exec.c')
part = re.sub(r"for name in sys.argv.*?:\n", lambda m: 'for name in %r:\n' % (names,), part, count=1)
part = part.replace("'hd2|Hd2|HD2|early|volume|_switch|Seconds'", "'KeyLight|leo_keys|kl[A-Z]|keylight'")
X = W + r'\xnu-hd2\xnu'
env = dict(os=os, re=re, shlex=shlex, subprocess=subprocess, sys=sys, X=X, out=out, A=apply.A.rstrip('\\'),
           R=X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO', E=X + r'\BUILD\obj\EXPORT_HDRS', CLANG=re.search(r"CLANG = r'(.*?)'", source).group(1))
exec(part, env)
GXX = r'E:\Tools\msys64\ucrt64\bin\g++.exe'
os.makedirs(out + r'\pc\libkern')
open(out + r'\pc\libkern\OSAtomic.h', 'w').close()
path = dict(os.environ, PATH=os.path.dirname(GXX) + os.pathsep + os.environ['PATH'])
subprocess.run([GXX, '-std=c++17', '-Wall', '-Wno-misleading-indentation', '-static', '-I' + out + r'\pc', '-iquote', HERE + r'\kernel',
                HERE + r'\test.cpp', '-o', out + r'\test.exe'], env=path, check=True)
bad = env['failed'] | subprocess.run([out + r'\test.exe'], env=path).returncode
sys.exit('FAILED' if bad else print('ALL OK'))
