"""check.py SCRATCH-DIR   apply_tls.py on a copy of kern_exec.c: write, phone compile (object only), undo gives the same bytes back.
Reads the kernel tree only. Idle. Does not run while out\\BUILD.lock exists. After hd2-settings\\b8\\check.py."""
import ctypes
import os
import re
import shlex
import shutil
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
H = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(H))
if os.path.exists(W + r'\out\BUILD.lock'):
    sys.exit('out\\BUILD.lock is there')
X, T = W + r'\xnu-hd2\xnu', os.path.join(os.path.abspath(sys.argv[1]), 'kcheck')
FILE = r'\bsd\kern\kern_exec.c'
os.makedirs(T + r'\bsd\kern', exist_ok=True)
shutil.copyfile(X + FILE, T + FILE)
with open(T + FILE, 'rb') as f:
    old = f.read()


def patch(*word):
    r = subprocess.run([sys.executable, '-B', H + r'\apply_tls.py', *word, '--tree', T], capture_output=True, text=True)
    print((r.stdout + r.stderr).strip())
    assert r.returncode == 0


E, R = X + r'\BUILD\obj\EXPORT_HDRS', X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
O = R + r'\bsd\RELEASE'
CLANG = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang.exe'
DEFS = ('KERNEL KERNEL_PRIVATE XNU_KERNEL_PRIVATE PRIVATE DRIVER_PRIVATE __MACHO__=1 APPLE NeXT __APPLE_API_PRIVATE __APPLE_API_UNSTABLE ARM __arm__ ARCH_PRIVATE '
        'IOASSERT=0 BOARD_CONFIG_QSD8250_LEO ARM_BOARD_CONFIG_QSD8250_LEO BSD_KERNEL_PRIVATE BSD_BUILD arm __ARM__')
cmd = [CLANG, '-target', 'armv7-apple-ios6.0', '-c', '-o', T + r'\kern_exec.o', '-x', 'c', '-std=gnu99', '-fno-builtin', '-nostdinc', '-O2', '-Wall', '-Wextra',
       '-Wno-undef-prefix', '-Wno-unknown-warning-option', '-Wno-nullability-completeness', '-Wno-incompatible-library-redeclaration'] + ['-D' + d for d in DEFS.split()]
with open(O + r'\Makefile') as f:
    m = re.search(r'^IDENT=(.*)', f.read(), re.M)
cmd += shlex.split(m.group(1)) if m else []
cmd += ['-I' + O, '-include', O + r'\meta_features.h', '-I' + X + r'\bsd']
cmd += ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')]
cmd += ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + r'\iokit']
for d in (X + r'\osfmk\libsa', X + r'\osfmk', X + r'\bsd', A, R + r'\osfmk\RELEASE'):
    cmd += ['-idirafter', d]
cmd += ['-iquote', X + r'\bsd\kern', T + FILE]


def compile_it():
    r = subprocess.run(cmd, capture_output=True, text=True, creationflags=0x40 | 0x08000000)
    lines = [re.sub(r'^.*?kern_exec\.c:\d+:\d+: ', '', x) for x in r.stderr.splitlines() if ' error: ' in x or ' warning: ' in x]
    print('phone compile:', 'OK' if r.returncode == 0 else 'FAILED', '%d warnings' % len(lines))
    return r.returncode, lines, r.stderr


before = compile_it()
patch('write')
after = compile_it()
for x in after[1]:
    if x not in before[1] or 'tls' in x:
        print('  new:', x)
if after[0]:
    print(after[2][:3000])
patch('undo')
with open(T + FILE, 'rb') as f:
    assert f.read() == old, 'undo does not give the same bytes'
print('undo: same bytes')
sys.exit(after[0])
