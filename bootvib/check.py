"""check.py NEW-SCRATCH-DIR   undo round trip, phone compile of IOS6LeoAlerts.cpp, PC test of the real motor code. Idle priority."""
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
os.makedirs(out)
sys.path.insert(0, HERE)
import apply  # noqa: E402

assert apply.build(True, apply.build()) == apply.read(apply.AL)
print('undo round trip: OK')
subprocess.run([sys.executable, '-B', HERE + r'\apply.py', 'out', out], check=True)
source = open(W + r'\hd2-settings\check.py', encoding='utf-8').read()
part = source[source.index("defs = 'KERNEL"):source.index("sys.exit('FAILED'")]
part = re.sub(r"for name in sys.argv.*?:\n", "for name in ('IOS6LeoAlerts.cpp',):\n", part, count=1)
part = part.replace("'hd2|Hd2|HD2|early|volume|_switch|Seconds'", "'vib|vs[A-Z]|format'")
X = W + r'\xnu-hd2\xnu'
env = dict(os=os, re=re, shlex=shlex, subprocess=subprocess, sys=sys, X=X, out=out, A=apply.A.rstrip('\\'),
           R=X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO', E=X + r'\BUILD\obj\EXPORT_HDRS', CLANG=re.search(r"CLANG = r'(.*?)'", source).group(1))
exec(part, env)
t = open(out + r'\IOS6LeoAlerts.cpp', encoding='latin1').read().replace('\r\n', '\n')
cut = t[t.index('static bool vibBoot;'):t.index('static bool motorReady(void){')]
cut, n = re.subn(r'__asm__ __volatile__\([^;]*;', '', cut)
assert n == 1
open(out + r'\motor.inc', 'w', newline='\n').write(cut)
GXX = r'E:\Tools\msys64\ucrt64\bin\g++.exe'
path = dict(os.environ, PATH=os.path.dirname(GXX) + os.pathsep + os.environ['PATH'])
subprocess.run([GXX, '-std=c++17', '-Wall', '-Wno-misleading-indentation', '-Wno-unused', '-static', '-I' + out, HERE + r'\test.cpp',
                '-o', out + r'\test.exe'], env=path, check=True)
bad = env['failed'] | subprocess.run([out + r'\test.exe'], env=path).returncode
sys.exit('FAILED' if bad else print('ALL OK'))
