"""check.py SCRATCH-DIR   single compile of the two changed kernel files, and host_test.cpp on this PC. Writes only into SCRATCH-DIR."""
import os
import subprocess
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
X, T, out = W + r'\xnu-hd2\xnu', W + r'\accel', os.path.abspath(sys.argv[1])
E, O = X + r'\BUILD\obj\EXPORT_HDRS', X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO\iokit\RELEASE'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
CLANG = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe'
GXX = r'E:\Tools\msys64\ucrt64\bin\g++.exe'
os.makedirs(out, exist_ok=True)
subprocess.run([sys.executable, T + r'\tools\patch_accel.py', '--out', out], check=True)
open(out + r'\IOS7LeoHIDTouch.cpp', 'wb').write(open(A + r'\IOS7LeoHIDTouch.cpp', 'rb').read())   # so that it includes the new header
defs = 'KERNEL KERNEL_PRIVATE XNU_KERNEL_PRIVATE PRIVATE DRIVER_PRIVATE __MACHO__=1 APPLE NeXT __APPLE_API_PRIVATE __APPLE_API_UNSTABLE ARM __arm__ ARCH_PRIVATE IOASSERT=0 BOARD_CONFIG_QSD8250_LEO ARM_BOARD_CONFIG_QSD8250_LEO'
for name in ('IOS7LeoHIDTouch.cpp', 'IOS6LeoUSBSerial.cpp'):
    cmd = [CLANG, '-target', 'armv7-apple-ios6.0', '-c', '-o', out + '\\' + name + '.o', '-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions',
           '-fno-builtin', '-nostdinc', '-O2', '-Wall', '-Wno-deprecated-register', '-Wno-unknown-warning-option', '-Wno-nullability-completeness',
           '-Wno-inconsistent-missing-override', '-Wno-overloaded-virtual'] + ['-D' + d for d in defs.split()]
    cmd += ['-I' + O, '-include', O + r'\meta_features.h']
    cmd += ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')]
    cmd += ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + r'\iokit']
    for d in (X + r'\osfmk\libsa', X + r'\osfmk', A):
        cmd += ['-idirafter', d]
    r = subprocess.run(cmd + ['-iquote', A, out + '\\' + name], capture_output=True, text=True)
    print('\n'.join(x for x in r.stderr.splitlines() if ' error' in x or ('IOS6LeoAccel' in x and 'warning' in x))[:3000])
    print(name, 'phone compile:', 'OK' if r.returncode == 0 else 'FAILED')
env = dict(os.environ, PATH=os.path.dirname(GXX) + os.pathsep + os.environ['PATH'])
subprocess.run([GXX, '-std=c++17', '-static', '-I' + out, T + r'\tools\host_test.cpp', '-o', out + r'\accel_test.exe'], env=env, check=True)
for arg in ([], ['command']):
    assert subprocess.run([out + r'\accel_test.exe'] + arg, env=env).returncode == 0
