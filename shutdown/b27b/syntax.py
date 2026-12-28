"""syntax.py   the changed C++ and C files of b27b by the phone's compiler, syntax only; writes only into out here and removes it"""
import os
import runpy
import shutil
import subprocess
import sys
sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
sys.argv = ['b27b.py', 'check']
g = runpy.run_path(H + r'\b27b.py')
a = g['a']
X, OUT = a.X.rstrip('\\'), H + r'\out'
new = a.build(False)
CL = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang'
E, O = X + r'\BUILD\obj\EXPORT_HDRS', X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO\iokit\RELEASE'
D = ('KERNEL KERNEL_PRIVATE XNU_KERNEL_PRIVATE PRIVATE DRIVER_PRIVATE __MACHO__=1 APPLE NeXT __APPLE_API_PRIVATE __APPLE_API_UNSTABLE '
     'ARM __arm__ ARCH_PRIVATE IOASSERT=0 BOARD_CONFIG_QSD8250_LEO ARM_BOARD_CONFIG_QSD8250_LEO')
deep = OUT + '\\' + a.A.rstrip('\\')
bad = 0
shutil.copytree(X + r'\pexpert\arm', OUT + r'\pexpert\arm')
try:
    os.makedirs(deep)
    for f in a.NEW:
        shutil.copy(H + '\\' + f, deep)
    for f, t in new.items():
        if 'kern_exec' not in f:
            with open(OUT + '\\' + f, 'wb') as o:
                o.write(t)
    shutil.copy(a.X + a.A + 'IOS6LeoGLSwitch.cpp', deep)
    for f in ('IOS7LeoDisplay.cpp',):
        shutil.copy(a.X + a.A + f, deep)
    for f in (a.A + 'IOS7LeoDisplay.cpp', a.A + 'IOS7LeoHIDTouch.cpp', a.A + 'IOS6LeoGLSwitch.cpp'):
        cmd = [CL + '++.exe', '-target', 'armv7-apple-ios6.0', '-fsyntax-only', '-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions', '-fno-builtin', '-nostdinc', '-O2',
               '-mfpu=none', '-Wall', '-Wno-overloaded-virtual', '-Wno-inconsistent-missing-override', '-Wno-deprecated-register', '-Wno-unknown-warning-option',
               '-Wno-nullability-completeness', '-Wno-parentheses', '-Wno-incompatible-library-redeclaration', '-Wno-undef-prefix']
        cmd += ['-D' + d for d in D.split()] + ['-I' + O, '-include', O + r'\meta_features.h', '-iquote', deep, '-iquote', a.X + a.A.rstrip('\\')]
        cmd += ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')]
        cmd += ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + r'\iokit', '-idirafter', X + r'\osfmk\libsa', '-idirafter', X + r'\osfmk']
        r = subprocess.run(cmd + [OUT + '\\' + f], capture_output=True, text=True, creationflags=0x40 | 0x08000000)
        bad |= r.returncode
        print(os.path.basename(f), 'OK' if not r.returncode else 'FAILED', '\n'.join(s for s in r.stderr.splitlines() if ' error' in s or 'warning' in s)[:2500])
finally:
    shutil.rmtree(OUT)
print('FAILED' if bad else 'ALL OK')