"""check.py SCRATCH-DIR   apply + undo round trip on copies (on top of the modem side), the PC test, and the phone compile of both changed
C++ files. Writes only into SCRATCH-DIR. Idle, one compiler at a time. The kernel is not linked here."""
import ctypes
import importlib.util
import os
import re
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
ctypes.windll.kernel32.SetErrorMode(0x8003)
sys.dont_write_bytecode = True
HERE, out = os.path.dirname(os.path.abspath(__file__)), os.path.abspath(sys.argv[1])
CELL = os.path.dirname(os.path.dirname(HERE))
os.makedirs(out, exist_ok=True)


def load(path):
    spec = importlib.util.spec_from_file_location(os.path.basename(os.path.dirname(path)) + '_apply', path)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


mine, modem = load(HERE + r'\apply.py'), load(CELL + r'\modem\apply.py')
A, X = mine.A, mine.X
written = os.path.exists(A + 'IOS6LeoCell.h')
texts = {} if written else modem.change({}, False)
texts.setdefault(mine.FILES, open(mine.FILES, 'rb').read())
new = mine.change(dict(texts), False)
assert {p: mine.change(dict(new), True)[p] for p in texts} == texts
print('undo round trip: OK (modem side %s)' % ('is in the tree' if written else 'taken from its patch'), flush=True)
for p, t in list(new.items()) + [(n, open(s, 'rb').read()) for n, s in modem.NEW + mine.NEW]:
    with open(os.path.join(out, os.path.basename(p)), 'wb') as f:
        f.write(t)

BIN = r'E:\Tools\msys64\ucrt64\bin'
env = dict(os.environ, PATH=BIN + os.pathsep + os.environ['PATH'])
with open(HERE + r'\IOS6LeoCellNet.cpp') as f:
    body = f.read()
with open(out + r'\body.inc', 'w') as f:
    f.write(body[body.index('#include "leo_cell_rules.h"'):])
subprocess.run([BIN + r'\g++.exe', '-std=c++17', '-O1', '-static', '-Wall', '-Wextra', '-I' + out, '-I' + HERE, HERE + r'\test_kernel.cpp', '-o', out + r'\test_kernel.exe'], env=env, check=True)
r = subprocess.run([out + r'\test_kernel.exe'], env=env, capture_output=True, text=True, timeout=60)
print('test_kernel:', r.stdout.strip(), flush=True)
failed = r.returncode

E = X + r'\BUILD\obj\EXPORT_HDRS'
CLANG = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe'
defs = ('KERNEL KERNEL_PRIVATE XNU_KERNEL_PRIVATE PRIVATE DRIVER_PRIVATE __MACHO__=1 APPLE NeXT __APPLE_API_PRIVATE __APPLE_API_UNSTABLE ARM '
        '__arm__ ARCH_PRIVATE IOASSERT=0 BOARD_CONFIG_QSD8250_LEO ARM_BOARD_CONFIG_QSD8250_LEO').split()
O = X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO\iokit\RELEASE'
for name in ('IOS6LeoCellNet.cpp', 'IOS6LeoAudio.cpp'):
    cmd = [CLANG, '-target', 'armv7-apple-ios6.0', '-c', '-o', out + '\\' + name + '.o', '-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions',
           '-Wno-overloaded-virtual', '-Wno-inconsistent-missing-override', '-fno-builtin', '-nostdinc', '-O2', '-Wall', '-Wno-deprecated-register', '-Wno-undef-prefix',
           '-Wno-unknown-warning-option', '-Wno-nullability-completeness'] + ['-D' + d for d in defs]
    cmd += ['-I' + O, '-include', O + r'\meta_features.h']
    cmd += ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')]
    cmd += ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + r'\iokit']
    for d in (X + r'\osfmk\libsa', X + r'\osfmk', X + r'\libkern', X + r'\bsd', A.rstrip('\\')):
        cmd += ['-idirafter', d]
    r = subprocess.run(cmd + ['-iquote', out, '-iquote', A.rstrip('\\'), out + '\\' + name], capture_output=True, text=True, encoding='utf-8', errors='replace')
    failed |= r.returncode
    print('\n'.join(x for x in r.stderr.splitlines() if ' error' in x or 'CellNet' in x and 'warning' in x)[:4000])
    print(name, 'phone compile:', 'OK' if not r.returncode else 'FAILED', flush=True)
nm = os.path.dirname(CLANG) + r'\llvm-nm.exe'
r = subprocess.run([nm, '-u', out + r'\IOS6LeoCellNet.cpp.o'], capture_output=True, text=True)
print('needs from the kernel:', ' '.join(re.findall(r'(_\w+)', r.stdout)))
sys.exit('FAILED' if failed else print('ALL OK'))
