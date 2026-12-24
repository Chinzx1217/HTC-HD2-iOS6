"""check_fake.py SCRATCH-DIR [--pc-only]   phone compile of apply_fake.py's result, compass_test.cpp again on it, and compass_fake_test.cpp
(the made-up movement through the real driver, then our maths: fixed error, tilt, heading). Writes only into SCRATCH-DIR."""
import os
import re
import shutil
import subprocess
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
X, C, out = W + r'\xnu-hd2\xnu', W + r'\compass', os.path.abspath(sys.argv[1])
E, O = X + r'\BUILD\obj\EXPORT_HDRS', X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO\iokit\RELEASE'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
CLANG = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe'
GXX = r'E:\Tools\msys64\ucrt64\bin\g++.exe'
if 'leo_mfake' in open(A + r'\IOS6LeoCompass.h', encoding='latin1').read():
    for n in ('IOS6LeoAccel.h', 'IOS6LeoCompass.h'):
        shutil.copyfile(A + '\\' + n, out + '\\' + n)
else:
    subprocess.run([sys.executable, '-B', C + r'\apply_fake.py', 'out', out], check=True)
for n in ('IOS7LeoHIDTouch.cpp', 'leo_touch_transport.c'):
    shutil.copyfile(A + '\\' + n, out + '\\' + n)
defs = 'KERNEL KERNEL_PRIVATE XNU_KERNEL_PRIVATE PRIVATE DRIVER_PRIVATE __MACHO__=1 APPLE NeXT __APPLE_API_PRIVATE __APPLE_API_UNSTABLE ARM __arm__ ARCH_PRIVATE IOASSERT=0 BOARD_CONFIG_QSD8250_LEO ARM_BOARD_CONFIG_QSD8250_LEO'
cmd = [CLANG, '-target', 'armv7-apple-ios6.0', '-c', '-o', out + r'\touch.o', '-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions',
       '-Wno-overloaded-virtual', '-Wno-inconsistent-missing-override', '-fno-builtin', '-nostdinc', '-O2', '-Wall', '-Wno-deprecated-register',
       '-Wno-unknown-warning-option', '-Wno-nullability-completeness'] + ['-D' + d for d in defs.split()]
cmd += ['-I' + O, '-include', O + r'\meta_features.h'] + ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')]
cmd += ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + r'\iokit']
for d in (X + r'\osfmk\libsa', X + r'\osfmk', A):
    cmd += ['-idirafter', d]
bad = 0
if '--pc-only' not in sys.argv:
    r = subprocess.run(cmd + ['-iquote', out, '-iquote', A, out + r'\IOS7LeoHIDTouch.cpp'], capture_output=True, text=True)
    print('\n'.join(x for x in r.stderr.splitlines() if ' error' in x or (re.search('Compass|Accel', x) and 'warning' in x))[:3000])
    print('phone compile:', 'OK' if r.returncode == 0 else 'FAILED')
    bad = r.returncode
mock = open(W + r'\accel\tools\host_test.cpp', encoding='utf-8').read().split('// ---- microP + BMA150 ----')[0]
open(out + r'\mock.h', 'w').write(mock.replace('class IOS6LeoAccelService;', 'class IOS6LeoAccelService; class IOS6LeoCompassService;'))
t = open(out + r'\leo_touch_transport.c', encoding='latin1').read()
open(out + r'\chip_bus.inc', 'w', encoding='latin1').write(''.join(re.findall(r'^int leo_touch_compass_\w+\(.*?^}\n', t, re.S | re.M)))
env = dict(os.environ, PATH=os.path.dirname(GXX) + os.pathsep + os.environ['PATH'])
for name, runs in (('compass_test', ('', 'command', 'map', 'saturated', 'reversed', 'stuck')), ('compass_fake_test', ('1', '2'))):
    subprocess.run([GXX, '-std=c++17', '-static', '-I' + out, '-iquote', out, '-iquote', A, C + '\\' + name + '.cpp', '-o', out + '\\' + name + '.exe'], env=env, check=True)
    for arg in runs:
        print('---', name, arg or 'normal')
        sys.stdout.flush()
        bad |= subprocess.run([out + '\\' + name + '.exe'] + ([arg] if arg else []), env=env).returncode
sys.exit('FAILED' if bad else print('ALL TESTS OK'))