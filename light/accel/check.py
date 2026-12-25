"""check.py NEW-SCRATCH-DIR [pc]   before apply only: undo round trip, the reply test and the bus model test of light\\i2c (old files, then changed ones) and, without `pc`,
the phone compile of the changed sources. Writes only into the scratch folder. Idle priority, one compiler at a time."""
import ctypes
import os
import re
import shlex
import shutil
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
W, out = os.path.dirname(os.path.dirname(HERE)), os.path.abspath(sys.argv[1])
os.makedirs(out + r'\old')
sys.path.insert(0, HERE)
import apply  # noqa: E402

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
    shutil.copyfile(p, out + '\\old\\' + os.path.basename(p))
for n in ('leo_touch_bus_clear.h', 'IOS7LeoHIDTouch.cpp'):
    for d in (out, out + r'\old'):
        shutil.copyfile(apply.A + n, d + '\\' + n)

BIN = r'E:\Tools\msys64\ucrt64\bin'
env = dict(os.environ, PATH=BIN + os.pathsep + os.environ['PATH'])
failed = 0
for test, exe, folder, extra in [(x, *y) for x in (HERE + r'\reply_test.c', W + r'\light\i2c\bus_model_test.c') for y in (('old.exe', out + r'\old', ['-DOLD']), ('new.exe', out, []))]:
    cmd = [BIN + r'\gcc.exe', '-std=gnu99', '-O1', '-Wall', '-Wno-misleading-indentation', '-Wno-unused-function', '-static', '-iquote', folder] + extra
    subprocess.run(cmd + [test, '-o', out + '\\' + exe], env=env, check=True)
    r = subprocess.run([out + '\\' + exe], env=env, timeout=300).returncode
    failed |= 0 if extra else r
sys.stdout.flush()

if sys.argv[2:] != ['pc']:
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
