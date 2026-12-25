"""check.py NEW-SCRATCH-DIR   before apply only: undo round trip, the PC tests and the phone compile of the three changed files.
Writes only into the scratch folder. Idle priority, one compiler at a time."""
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
import importlib.util  # noqa: E402
spec = importlib.util.spec_from_file_location('touchbus', HERE + r'\apply.py')
mine = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mine)
apply = mine.base

new = apply.build()
back = dict(new)
for path, a, b in reversed(apply.EDITS):
    eol = b'\r\n' if back[path].count(b'\r\n') * 2 > back[path].count(b'\n') else b'\n'
    a, b = (x.encode().replace(b'\n', eol) for x in (a, b))
    assert back[path].count(b) == 1, (path, b[:60])
    back[path] = back[path].replace(b, a)
assert all(open(p, 'rb').read() == t for p, t in back.items())
print('undo round trip: OK', flush=True)
for p, t in new.items():
    with open(os.path.join(out, os.path.basename(p)), 'wb') as f:
        f.write(t)

BIN = r'E:\Tools\msys64\ucrt64\bin'
env = dict(os.environ, PATH=BIN + os.pathsep + os.environ['PATH'])
failed = 0
for test in (HERE + r'\late_test.c', W + r'\light\i2c\bus_model_test.c', W + r'\light\accel\reply_test.c'):
    exe = out + '\\' + os.path.basename(test)[:-2] + '.exe'
    subprocess.run([BIN + r'\gcc.exe', '-std=gnu99', '-O1', '-w', '-static', '-iquote', out, '-iquote', apply.A.rstrip('\\'), test, '-o', exe], env=env, check=True)
    r = subprocess.run([exe], env=env, timeout=300, capture_output=True, text=True)
    print(os.path.basename(test), 'exit', r.returncode, r.stdout.strip().splitlines()[-1], flush=True)
    failed |= r.returncode

source = open(W + r'\standby\check.py', encoding='utf-8').read()     # its compile commands, for these files
part = source[source.index("defs = 'KERNEL"):source.index("mock = open(")]
names = ('leo_touch_transport.c', 'IOS7LeoHIDTouch.cpp')
part, n = re.subn(r"for name in \(.*?\):\n", lambda m: 'for name in %r:\n' % (names,), part, count=1, flags=re.S)
assert n == 1
X = W + r'\xnu-hd2\xnu'
ns = dict(os=os, re=re, shlex=shlex, subprocess=subprocess, sys=sys, X=X, out=out, A=apply.A.rstrip('\\'),
          R=X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO', E=X + r'\BUILD\obj\EXPORT_HDRS', CLANG=re.search(r"CLANG = r'(.*?)'", source).group(1))
exec(part, ns)
sys.exit('FAILED' if failed | ns['failed'] else print('ALL OK'))
