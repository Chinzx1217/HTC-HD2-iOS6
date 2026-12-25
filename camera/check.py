"""check.py [SCRATCH-DIR]   the changed kernel files as they would be after apply.py: compile for the phone (objects only, no
kernel build), and camera_test.cpp on this PC. Writes only into SCRATCH-DIR (default work\\camera\\out). Needs the headers of an earlier build."""
import os
import subprocess
import sys

sys.stdout.reconfigure(line_buffering=True)

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
X, C = W + r'\xnu-hd2\xnu', W + r'\camera'
out = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else C + r'\out'
E, O = X + r'\BUILD\obj\EXPORT_HDRS', X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO\iokit\RELEASE'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
CLANG = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe'
GXX = r'E:\Tools\msys64\ucrt64\bin\g++.exe'
if os.path.exists(A + r'\IOS6LeoCamera.h'):
    sys.exit('the patch is in the tree: undo it first')
subprocess.run([sys.executable, '-B', C + r'\apply.py', 'out', out], check=True)
bad = 0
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
    print('\n'.join(x for x in r.stderr.splitlines() if ' error' in x or ('LeoCamera.h' in x and 'warning' in x))[:3000])
    print(name, 'phone compile:', 'OK' if r.returncode == 0 else 'FAILED')
    bad |= r.returncode
env = dict(os.environ, PATH=os.path.dirname(GXX) + os.pathsep + os.environ['PATH'])
subprocess.run([GXX.replace('g++', 'gcc'), '-O1', '-Wall', '-iquote', out, '-c', out + r'\leo_touch_transport.c', '-o', out + r'\transport_pc.o'], env=env, check=True)
subprocess.run([GXX, '-std=c++17', '-O1', '-static', '-iquote', out, '-I' + out, C + r'\camera_test.cpp', out + r'\transport_pc.o', '-o', out + r'\camera_test.exe'], env=env, check=True)
for arg in ('normal', 'evt4', 'nack', 'finger', 'dead', 'pin', 'vfeclock', 'nomem', 'nohalt', 'short', 'overrun'):
    r = subprocess.run([out + r'\camera_test.exe', arg] + ([out + r'\dump.txt'] if arg == 'normal' else []), env=env, capture_output=True, text=True, timeout=60)
    print('---', arg, r.returncode, r.stdout if arg == 'normal' or r.returncode else r.stdout.splitlines()[-1])
    bad |= r.returncode
sys.exit('FAILED' if bad else print('ALL TESTS OK'))
