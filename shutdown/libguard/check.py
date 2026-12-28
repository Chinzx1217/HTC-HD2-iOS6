"""check.py   kern_exec.c of the tree, and with this patch, by the phone's compiler with the flags of bsd's own Makefile. Syntax only; one file at a time beside this one, removed."""
import os
import re
import runpy
import shlex
import subprocess
import sys
sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
sys.argv = ['x']
t = runpy.run_path(H + r'\apply.py')['a']
R, F = t.X.rstrip('\\'), r'bsd\kern\kern_exec.c'
B = R + r'\BUILD\obj'
O = B + r'\RELEASE_ARM_QSD8250_LEO\bsd\RELEASE'
m = open(O + r'\Makefile', encoding='latin-1').read().replace('\\\n', ' ')
ident = shlex.split(re.search(r'^IDENT=(.*)$', m, re.M).group(1))
D = ('APPLE KERNEL KERNEL_PRIVATE XNU_KERNEL_PRIVATE PRIVATE __MACHO__=1 NeXT __APPLE_API_PRIVATE __APPLE_API_UNSTABLE BSD_KERNEL_PRIVATE '
     'ARM arm __ARM__ __arm__ PAGE_SIZE_FIXED ARCH_PRIVATE DRIVER_PRIVATE BOARD_CONFIG_QSD8250_LEO ARM_BOARD_CONFIG_QSD8250_LEO')
cmd = [r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang.exe', '-target', 'armv7-apple-ios6.0', '-fsyntax-only',
       '-fno-builtin', '-nostdinc', '-O2', '-mfpu=none', '-Wall', '-Wno-undef-prefix', '-ferror-limit=30', '-x', 'c', '-std=gnu99', '-include', O + r'\meta_features.h'] + ident
cmd += ['-D' + d for d in D.split()] + ['-I' + O, '-I' + R + r'\bsd', '-iquote', R + r'\bsd\kern']
cmd += ['-I' + B + r'\EXPORT_HDRS' + s for s in (r'\bsd', r'\osfmk', r'\iokit', r'\libkern', r'\pexpert', r'\security', r'\libsa', r'\libmisc')]
cmd += ['-I' + B + r'\EXTERN_HDRS', '-I' + R + r'\EXTERNAL_HEADERS', '-I' + R + r'\EXTERNAL_HEADERS\bsd']
T, out = H + r'\kern_exec_check.c', []
for name, data in (('tree', open(R + '\\' + F, 'rb').read()), ('patched', t.build(False, {})[F])):
    open(T, 'wb').write(data)
    try:
        r = subprocess.run(cmd + [T], capture_output=True, text=True, creationflags=0x40 | 0x08000000)
    finally:
        os.remove(T)
    e = [s for s in r.stderr.splitlines() if ' error' in s]
    k = sorted(re.sub(r':\d+:\d+:', ':', s) for s in r.stderr.splitlines() if 'warning:' in s)
    out.append((r.returncode, k))
    print(name, 'OK' if not r.returncode else 'FAILED', '%d warnings' % len(k), '\n'.join(e)[:3000])
print('same warnings' if out[0][1] == out[1][1] else 'WARNINGS DIFFER')
sys.exit(1 if out[0][0] or out[1][0] else 0)