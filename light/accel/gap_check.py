"""gap_check.py NEW-SCRATCH-DIR [pc]   before apply_gap.py write: undo round trip, burst test (old, then new) and, without `pc`, the phone compile.
Writes only into the scratch folder. Idle priority."""
import ctypes
import os
import re
import shlex
import shutil
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x20 if 'normal' in sys.argv else 0x40)   # normal: only when main allows it
sys.dont_write_bytecode = True
HERE, out = os.path.dirname(os.path.abspath(__file__)), os.path.abspath(sys.argv[1])
W = os.path.dirname(os.path.dirname(HERE))
os.makedirs(out + r'\old')
os.makedirs(out + r'\test')
sys.path.insert(0, HERE)
import apply_gap  # noqa: E402
apply = apply_gap.base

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
shutil.copyfile(apply.ACC, out + r'\old\IOS6LeoAccel.h')

with open(W + r'\accel\tools\host_test.cpp', encoding='utf-8') as f:
    model = f.read()
model = model[:model.index('int main(')]
for a, b in (('#define IOLog(...) ((void)0)', '#define IOLog(...) ((void)0)\n#define private public'),
             ('struct LeoTouchState { unsigned ready, last_contacts, releases; };', 'struct LeoTouchState { unsigned ready, last_contacts, releases, gsensor_split, last_diagnostic; };'),
             ('LEO_TOUCH_BUS_ERROR = -4,', 'LEO_TOUCH_BUS_ERROR = -4, LEO_TOUCH_TIMEOUT = -3,'),
             ('static int failing;', 'static int failing, chance, nackOnly, onlyWay = -1; static bool dead, quarantine; static uint64_t held, longestHeld;\n'
              'static int lose(bool reading) { bool f = dead || (chance && rand() % 100 < chance) || (reading && onlyWay >= 0 && (int)leoAuxBusOwner->state.gsensor_split != onlyWay); bool nack = nackOnly || rand() & 1; uint64_t t = !f ? 700000 : nack ? 300000 : 20000000; T += t; held += t; if (t > longestHeld) longestHeld = t;\n'
              ' if (quarantine) { leoAuxBusOwner->state.ready = 0; return LEO_TOUCH_TIMEOUT; } return f ? (nack ? LEO_TOUCH_BUS_ERROR : LEO_TOUCH_TIMEOUT) : 0; }'),
             ('T += 300000; return failing ? (--failing, LEO_TOUCH_BUS_ERROR) : 0; }', 'return 0; }'),
             ('int r = gate(); if (r) return r; CHECK(!', 'int r = gate(); if (!r) r = lose(false); if (r) return r; CHECK(!'),
             ('int r = gate(); if (r) return r; CHECK(n == 2 && chip.spi);', 'int r = gate(); if (!r) r = lose(true); if (r) return r; CHECK(n == 2 && chip.spi);')):
    assert model.count(a) == 1, a
    model = model.replace(a, b)
with open(HERE + r'\gap_test.cpp', encoding='utf-8') as f:
    test = f.read()
with open(out + r'\test\test.cpp', 'w', encoding='utf-8') as f:
    f.write(model + test)
BIN = r'E:\Tools\msys64\ucrt64\bin'
env = dict(os.environ, PATH=BIN + os.pathsep + os.environ['PATH'])
failed = 0
for name, folder in (('old', out + r'\old'), ('new', out)):
    print('--', name, flush=True)
    subprocess.run([BIN + r'\g++.exe', '-std=c++17', '-O0', '-w', '-fno-access-control', '-static', '-I' + folder, '-iquote', folder, '-idirafter', apply.A.rstrip('\\'), out + r'\test\test.cpp', '-o', out + '\\' + name + '.exe'], env=env, check=True)
    r = subprocess.run([out + '\\' + name + '.exe'], env=env, timeout=300).returncode
    failed |= r if name == 'new' else 0
sys.stdout.flush()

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
