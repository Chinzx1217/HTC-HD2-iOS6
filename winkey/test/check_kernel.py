"""check_kernel.py NEW-SCRATCH-DIR [pc]   undo round trip, PC test of the patched key code, phone compile of the two changed files
(`pc` = without that). Writes only into SCRATCH-DIR (must not exist). Idle priority. Refuses to compile while out\\BUILD.lock exists."""
import ctypes
import os
import re
import shlex
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.windll.kernel32.GetCurrentProcess(), 0x40)
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W, out = os.path.dirname(HERE), os.path.abspath(sys.argv[1])
os.makedirs(out)                                    # never somebody else's folder
sys.path.insert(0, HERE)
import apply  # noqa: E402

texts = apply.build()
del texts[apply.IDENTITY[0]]                        # put back as a whole file
for path, old, new in reversed(apply.EDITS):
    eol = b'\r\n' if texts[path].count(b'\r\n') * 2 > texts[path].count(b'\n') else b'\n'
    a, b = (x.encode().replace(b'\n', eol) for x in (new, old))
    assert texts[path].count(a) == 1, (path, old[:60])
    texts[path] = texts[path].replace(a, b)
assert all(open(p, 'rb').read() == t for p, t in texts.items())
print('undo round trip: OK')
subprocess.run([sys.executable, '-B', HERE + r'\apply.py', 'out', out], check=True)

pc = out + r'\pc'
os.makedirs(pc)
hid = open(out + r'\IOS7LeoHIDTouch.cpp', encoding='latin1').read().replace('\r\n', '\n')
for name, start, end in (('winkey_part.inc', '  if((mask^oldKeys)&128U){\n', '  if(opened)(void)leo_button_capture('),
                         ('ringer_part.inc', '  if(opened && leoRingerWish', '  if(packetLogs<8U)')):
    assert hid.count(start) == 1
    a = hid.index(start)
    open(pc + '\\' + name, 'w', newline='\n').write(hid[a:hid.index(end, a)])
open(pc + r'\IOS6LeoButtonWire.h', 'wb').write(open(apply.A + 'IOS6LeoButtonWire.h', 'rb').read())
GXX = r'E:\Tools\msys64\ucrt64\bin\g++.exe'
path = dict(os.environ, PATH=os.path.dirname(GXX) + os.pathsep + os.environ['PATH'])
subprocess.run([GXX, '-std=c++17', '-Wall', '-Wno-misleading-indentation', '-Wno-unused', '-static', '-I' + pc, '-I' + out, HERE + r'\test\test_keys.cpp',
                '-o', pc + r'\test.exe'], env=path, check=True)
bad = subprocess.run([pc + r'\test.exe'], env=path).returncode
if sys.argv[2:] != ['pc']:
    if os.path.exists(W + r'\out\BUILD.lock'):
        sys.exit('out\\BUILD.lock is there: no phone compile')
    # the compile commands of hd2-settings\\check.py, for these files
    source = open(W + r'\hd2-settings\check.py', encoding='utf-8').read()
    part = source[source.index("defs = 'KERNEL"):source.index("sys.exit('FAILED'")]
    part = re.sub(r"for name in sys.argv.*?:\n", lambda m: "for name in ('IOS7LeoHIDTouch.cpp', 'kern_exec.c'):\n", part, count=1)
    part = part.replace("'hd2|Hd2|HD2|early|volume|_switch|Seconds'", "'[Ww]in|winkey|Ringer'")
    X = W + r'\xnu-hd2\xnu'
    env = dict(os=os, re=re, shlex=shlex, subprocess=subprocess, sys=sys, X=X, out=out, A=apply.A.rstrip('\\'),
               R=X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO', E=X + r'\BUILD\obj\EXPORT_HDRS', CLANG=re.search(r"CLANG = r'(.*?)'", source).group(1))
    exec(part, env)
    bad |= env['failed']
sys.exit('FAILED' if bad else print('ALL OK'))
