"""check_kernel.py OUT-DIR   compile the kernel files alone for the phone. Reads the kernel tree, writes only into OUT-DIR."""
import os
import subprocess
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
X, G, out = W + r'\xnu-hd2\xnu', W + r'\gpu-gl', os.path.abspath(sys.argv[1])
E, O = X + r'\BUILD\obj\EXPORT_HDRS', X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO\iokit\RELEASE'
CLANG = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe'
os.makedirs(out, exist_ok=True)
defs = ('KERNEL KERNEL_PRIVATE XNU_KERNEL_PRIVATE PRIVATE DRIVER_PRIVATE __MACHO__=1 APPLE NeXT __APPLE_API_PRIVATE __APPLE_API_UNSTABLE '
        'ARM __arm__ ARCH_PRIVATE IOASSERT=0 BOARD_CONFIG_QSD8250_LEO ARM_BOARD_CONFIG_QSD8250_LEO')
bad = 0
for f in ('IOS6LeoGLDriver.cpp', 'IOS6LeoGLSwitch.cpp', 'hd2gl_check.c', 'hd2gl_pm4.c', 'hd2gl_program.c'):
    cmd = [CLANG, '-target', 'armv7-apple-ios6.0', '-c', '-o', out + '\\' + f + '.o', '-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions',
           '-fno-builtin', '-nostdinc', '-O2', '-mfpu=none', '-Wall', '-Wno-deprecated-register', '-Wno-unknown-warning-option',
           '-Wno-nullability-completeness', '-Wno-inconsistent-missing-override', '-Wno-overloaded-virtual', '-Wno-parentheses']
    cmd += ['-D' + d for d in defs.split()] + ['-I' + O, '-include', O + r'\meta_features.h', '-I' + G + r'\kernel']
    cmd += ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')]
    cmd += ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + r'\iokit']
    for d in (X + r'\osfmk\libsa', X + r'\osfmk'):
        cmd += ['-idirafter', d]
    r = subprocess.run(cmd + [G + '\\kernel\\' + f], capture_output=True, text=True)
    lines = [x for x in r.stderr.splitlines() if ' error' in x or (f in x and 'warning' in x)]
    print(f, 'OK' if r.returncode == 0 else 'FAILED', '\n'.join(lines)[:3000])
    bad |= r.returncode
sys.exit(bad != 0)
