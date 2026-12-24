"""check.py   makes the changed files in storage2\\sdfix\\out, runs card_test.c on this PC and compiles the four files for the phone."""
import os
import subprocess
import sys

S = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(S))
out = S + r'\out'
X = W + r'\xnu-hd2\xnu'
E, B = X + r'\BUILD\obj\EXPORT_HDRS', X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
CLANG = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe'
GCC = r'E:\Tools\msys64\ucrt64\bin\gcc.exe'
QUIET = 0x40 | 0x08000000
subprocess.run([sys.executable, '-B', S + r'\apply.py', 'out', out], check=True)
env = dict(os.environ, PATH=os.path.dirname(GCC) + os.pathsep + os.environ['PATH'])
exe = out + r'\card_test.exe'
r = subprocess.run([GCC, '-std=gnu99', '-O1', '-Wall', '-Wno-misleading-indentation', '-static', '-I' + out, '-I' + A, S + r'\card_test.c', out + r'\leo_sdcc.c', '-o', exe],
                   env=env, creationflags=QUIET, capture_output=True, text=True)
print(r.stderr[:3000])
if r.returncode:
    sys.exit('PC BUILD FAILED')
r = subprocess.run([exe], creationflags=QUIET, timeout=120, capture_output=True, text=True)
print(r.stdout, r.returncode)
bad = r.returncode
sys.stdout.flush()
defs = 'KERNEL KERNEL_PRIVATE XNU_KERNEL_PRIVATE PRIVATE DRIVER_PRIVATE __MACHO__=1 APPLE NeXT __APPLE_API_PRIVATE __APPLE_API_UNSTABLE ARM __arm__ ARCH_PRIVATE IOASSERT=0 BOARD_CONFIG_QSD8250_LEO ARM_BOARD_CONFIG_QSD8250_LEO'
for name in ('leo_sdcc.c', 'IOS7LeoSDCC2.cpp', 'IOS7LeoHFSFile.cpp'):
    O = B + r'\iokit\RELEASE'
    lang = ['-x', 'c', '-std=gnu99'] if name.endswith('.c') else ['-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions', '-Wno-overloaded-virtual', '-Wno-inconsistent-missing-override']
    cmd = [CLANG, '-target', 'armv7-apple-ios6.0', '-c', '-o', out + '\\' + name + '.o'] + lang + ['-fno-builtin', '-nostdinc', '-O2', '-Wall', '-Wno-deprecated-register',
           '-Wno-unknown-warning-option', '-Wno-nullability-completeness', '-Wno-undef-prefix'] + ['-D' + d for d in defs.split()] + ['-I' + O, '-include', O + r'\meta_features.h']
    cmd += ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')]
    cmd += ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + r'\iokit', '-I' + X]
    for d in (X + r'\osfmk\libsa', X + r'\osfmk', A):
        cmd += ['-idirafter', d]
    r = subprocess.run(cmd + ['-iquote', out, '-iquote', A, out + '\\' + name], capture_output=True, text=True, creationflags=QUIET)
    print('\n'.join(x for x in r.stderr.splitlines() if ' error' in x or (name in x and 'warning' in x))[:4000])
    print(name, 'phone compile:', 'OK' if r.returncode == 0 else 'FAILED', flush=True)
    bad |= r.returncode
sys.exit('FAILED' if bad else print('ALL GOOD'))
