"""check.py NEW-SCRATCH-DIR [pc]   before apply only: undo round trip, the two PC tests and (without `pc`) the phone compile of the three
changed sources. Writes only into the scratch folder, which must not exist. Idle priority, one compiler at a time."""
import ctypes
import os
import re
import shlex
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.windll.kernel32.GetCurrentProcess(), 0x40)
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
W, out = os.path.dirname(os.path.dirname(HERE)), os.path.abspath(sys.argv[1])
os.makedirs(out)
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
failed = 0

BIN = r'E:\Tools\msys64\ucrt64\bin'
env = dict(os.environ, PATH=BIN + os.pathsep + os.environ['PATH'])
mock = open(W + r'\accel\tools\host_test.cpp', encoding='utf-8').read().split('// ---- microP + BMA150 ----')[0]
for a, b in (('class IOS6LeoAccelService;', 'class IOS6LeoAccelService; class IOS6LeoLightService;'),
             ('struct Packet { uint8_t b[60]; }', 'struct Packet { uint8_t b[72]; }'),
             ('CHECK(n == 60); Packet p; memcpy(p.b, d, 60);', 'CHECK(n == 72 || n == 56); Packet p; memset(p.b, 0, 72); memcpy(p.b, d, n);'),
             ('struct LeoTouchState { unsigned ready, last_contacts, releases; };', 'struct LeoTouchState { unsigned ready, last_contacts, releases, last_diagnostic; };'),
             ('LEO_TOUCH_BUS_ERROR = -4,', 'LEO_TOUCH_BUS_ERROR = -4, LEO_TOUCH_TIMEOUT = -3,')):
    assert mock.count(a) == 1, a
    mock = mock.replace(a, b)
os.makedirs(out + r'\pc')
with open(out + r'\pc\mock.h', 'w', encoding='utf-8') as f:
    f.write(mock)
quiet = ['-Wall', '-Wno-misleading-indentation', '-static', '-iquote', out + r'\pc', '-iquote', out]
for exe, cmd in ((r'\bus.exe', [BIN + r'\gcc.exe', '-std=gnu99'] + quiet + [HERE + r'\bus_test.c']),
                 (r'\light.exe', [BIN + r'\g++.exe', '-std=c++17'] + quiet + [HERE + r'\light_test.cpp'])):
    if subprocess.run(cmd + ['-o', out + exe], env=env).returncode:
        failed = 1
        continue
    failed |= subprocess.run([out + exe], env=env).returncode

if sys.argv[2:] != ['pc']:
    # the compile commands of standby\check.py, for these files
    source = open(W + r'\standby\check.py', encoding='utf-8').read()
    part = source[source.index("defs = 'KERNEL"):source.index("mock = open(")]
    names = ('IOS7LeoHIDTouch.cpp', 'IOS6LeoUSBSerial.cpp', 'leo_touch_transport.c')
    part, n = re.subn(r"for name in \(.*?\):\n", lambda m: 'for name in %r:\n' % (names,), part, count=1, flags=re.S)
    assert n == 1
    for name in ('IOS7LeoHIDTouch.cpp',):       # unchanged itself, but it includes the new header
        with open(apply.A + name, 'rb') as f, open(os.path.join(out, name), 'wb') as g:
            g.write(f.read())
    X = W + r'\xnu-hd2\xnu'
    ns = dict(os=os, re=re, shlex=shlex, subprocess=subprocess, sys=sys, X=X, out=out, A=apply.A.rstrip('\\'),
              R=X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO', E=X + r'\BUILD\obj\EXPORT_HDRS', CLANG=re.search(r"CLANG = r'(.*?)'", source).group(1))
    exec(part, ns)
    failed |= ns['failed']
sys.exit('FAILED' if failed else print('ALL OK'))
