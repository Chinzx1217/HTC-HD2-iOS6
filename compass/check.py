"""check.py SCRATCH-DIR   compile of the changed kernel files as they would be after apply.py, and compass_test.cpp on this PC. Writes only into SCRATCH-DIR."""
import os
import re
import subprocess
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
X, C, out = W + r'\xnu-hd2\xnu', W + r'\compass', os.path.abspath(sys.argv[1])
E, O = X + r'\BUILD\obj\EXPORT_HDRS', X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO\iokit\RELEASE'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
CLANG = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe'
GXX = r'E:\Tools\msys64\ucrt64\bin\g++.exe'
subprocess.run([sys.executable, '-B', C + r'\apply.py', 'out', out], check=True)
defs = 'KERNEL KERNEL_PRIVATE XNU_KERNEL_PRIVATE PRIVATE DRIVER_PRIVATE __MACHO__=1 APPLE NeXT __APPLE_API_PRIVATE __APPLE_API_UNSTABLE ARM __arm__ ARCH_PRIVATE IOASSERT=0 BOARD_CONFIG_QSD8250_LEO ARM_BOARD_CONFIG_QSD8250_LEO'
for name in ('IOS7LeoHIDTouch.cpp', 'IOS6LeoUSBSerial.cpp', 'leo_touch_transport.c'):
    lang = ['-x', 'c', '-std=gnu99'] if name.endswith('.c') else ['-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions', '-Wno-overloaded-virtual', '-Wno-inconsistent-missing-override']
    cmd = [CLANG, '-target', 'armv7-apple-ios6.0', '-c', '-o', out + '\\' + name + '.o'] + lang + ['-fno-builtin', '-nostdinc', '-O2', '-Wall',
           '-Wno-deprecated-register', '-Wno-unknown-warning-option', '-Wno-nullability-completeness'] + ['-D' + d for d in defs.split()]
    cmd += ['-I' + O, '-include', O + r'\meta_features.h']
    cmd += ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')]
    cmd += ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + r'\iokit']
    for d in (X + r'\osfmk\libsa', X + r'\osfmk', A):
        cmd += ['-idirafter', d]
    r = subprocess.run(cmd + ['-iquote', out, '-iquote', A, out + '\\' + name], capture_output=True, text=True)
    print('\n'.join(x for x in r.stderr.splitlines() if ' error' in x or ('ompass' in x and 'warning' in x))[:3000])
    print(name, 'phone compile:', 'OK' if r.returncode == 0 else 'FAILED')

mock = open(W + r'\accel\tools\host_test.cpp', encoding='utf-8').read().split('// ---- microP + BMA150 ----')[0]
open(out + r'\mock.h', 'w').write(mock.replace('class IOS6LeoAccelService;', 'class IOS6LeoAccelService; class IOS6LeoCompassService;'))
t = open(out + r'\leo_touch_transport.c').read()
open(out + r'\chip_bus.inc', 'w').write(''.join(re.findall(r'^int leo_touch_compass_\w+\(.*?^}\n', t, re.S | re.M)))
env = dict(os.environ, PATH=os.path.dirname(GXX) + os.pathsep + os.environ['PATH'])
subprocess.run([GXX, '-std=c++17', '-static', '-I' + out, '-iquote', A, C + r'\compass_test.cpp', '-o', out + r'\compass_test.exe'], env=env, check=True)
bad = 0
for arg in ('', 'command', 'map', 'saturated', 'reversed', 'stuck'):
    print('---', arg or 'normal')
    sys.stdout.flush()
    bad |= subprocess.run([out + r'\compass_test.exe'] + ([arg] if arg else []), env=env).returncode
sys.exit('FAILED' if bad else print('ALL TESTS OK'))
