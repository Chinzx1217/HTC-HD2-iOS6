"""tilt_check.py NEW-SCRATCH-DIR [pc]   before apply_tilt.py write: undo round trip, bus model (off, then on), and without `pc` the phone compile.
Writes only into the scratch folder. Idle priority."""
import ctypes
import os
import re
import shlex
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
HERE, out = os.path.dirname(os.path.abspath(__file__)), os.path.abspath(sys.argv[1])
W = os.path.dirname(os.path.dirname(HERE))
os.makedirs(out)
sys.path.insert(0, HERE)
import apply_gap  # noqa: E402
import apply_tilt  # noqa: E402
apply = apply_tilt.base
apply.EDITS = apply_tilt.merged()

new = apply.build()
back = dict(new)
for path, a, b in reversed(apply.EDITS):
    eol = b'\r\n' if back[path].count(b'\r\n') * 2 > back[path].count(b'\n') else b'\n'
    a, b = (x.encode().replace(b'\n', eol) for x in (a, b))
    assert back[path].count(b) == 1, (path, b[:60])
    back[path] = back[path].replace(b, a)
assert all(open(p, 'rb').read() == t for p, t in back.items())
print('undo round trip: OK', '' if apply.EDITS is apply_tilt.EDITS else '(together with apply_gap)', flush=True)
new.setdefault(apply_gap.CPP, open(apply_gap.CPP, 'rb').read())      # not changed here, compiled with the new headers
for p, t in new.items():
    with open(os.path.join(out, os.path.basename(p)), 'wb') as f:
        f.write(t)

with open(W + r'\accel\tools\host_test.cpp', encoding='utf-8') as f:
    m = f.read()
m = m[:m.index('int main(')]
m = m.replace('struct LeoTouchState { unsigned ready, last_contacts, releases; };\n', '#include "leo_touch_transport.c"\n')
m = re.sub(r'enum \{ LEO_TOUCH_OK = 0.*\n', '', m)
m = re.sub(r'static int gate\(\).*?(?=#include "IOS6LeoAccel.h")', '', m, flags=re.S)
with open(HERE + r'\tilt_test.cpp', encoding='utf-8') as f:
    m += f.read()
with open(out + r'\test.cpp', 'w', encoding='utf-8') as f:
    f.write(m)
BIN = r'E:\Tools\msys64\ucrt64\bin'
env = dict(os.environ, PATH=BIN + os.pathsep + os.environ['PATH'])
subprocess.run([BIN + r'\g++.exe', '-std=c++17', '-O1', '-w', '-fpermissive', '-fno-access-control', '-static', '-I' + out, '-idirafter', apply.A.rstrip('\\'),
                out + r'\test.cpp', '-o', out + r'\test.exe'], env=env, check=True)
failed = 0
for share, space in ('00', '10', '11'):
    print('-- leo_gtouch=%s leo_micro_space=%s' % (share, space), flush=True)
    failed |= subprocess.run([out + r'\test.exe', share, space], env=env, timeout=300).returncode

if 'pc' not in sys.argv[2:]:
    source = open(W + r'\standby\check.py', encoding='utf-8').read()     # its compile commands, for these files
    part = source[source.index("defs = 'KERNEL"):source.index("mock = open(")]
    names = ('leo_touch_transport.c', 'IOS7LeoHIDTouch.cpp')
    part, n = re.subn(r"for name in \(.*?\):\n", lambda m: 'for name in %r:\n' % (names,), part, count=1, flags=re.S)
    assert n == 1
    X = W + r'\xnu-hd2\xnu'
    ns = dict(os=os, re=re, shlex=shlex, subprocess=subprocess, sys=sys, X=X, out=out, A=apply.A.rstrip('\\'),
              R=X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO', E=X + r'\BUILD\obj\EXPORT_HDRS', CLANG=re.search(r"CLANG = r'(.*?)'", source).group(1))
    exec(part, ns)
    failed |= ns['failed']
sys.exit('FAILED' if failed else print('ALL OK'))
