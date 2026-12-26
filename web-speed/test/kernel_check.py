"""kernel_check.py SCRATCH-DIR   web-speed\\kernel\\apply.py on copies: round trip, both orders with wifi-join\\kernel\\apply.py, phone syntax and warnings,
webtime_test.cpp on the PC. Nothing of the tree is written, nothing is built. Idle priority."""
import ctypes
import os
import shutil
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.windll.kernel32.GetCurrentProcess(), 0x40)
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(HERE))
MY, JOIN = W + r'\web-speed\kernel', W + r'\wifi-join\kernel\apply.py'
X = W + r'\xnu-hd2\xnu'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
CLANG = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe'
GPP = r'E:\Tools\msys64\ucrt64\bin\g++.exe'
out = os.path.abspath(sys.argv[1])
NAMES = ['IOS6LeoWiFiNetwork.cpp', 'IOS6LeoWiFiController.cpp', 'IOS6LeoUSBSerial.cpp', 'leo_wifi_runtime.h', 'leo_wifi_sdio.h', 'leo_wifi_sdio.c']


def fresh():
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    for n in NAMES:
        shutil.copyfile(A + '\\' + n, out + '\\' + n)


def tool(path, *a):
    r = subprocess.run([sys.executable, '-B', path] + list(a), capture_output=True, text=True)
    assert r.returncode == 0, (path, a, r.stdout, r.stderr)
    return r.stdout.strip()


def same():
    return all(open(A + '\\' + n, 'rb').read() == open(out + '\\' + n, 'rb').read() for n in NAMES) and not os.path.exists(out + r'\IOS6LeoWebTime.h')


mine = MY + r'\apply.py'
fresh()
print(tool(mine, 'at', out, 'write'), '/', tool(mine, 'at', out, 'undo'), '/ round trip', same())
assert same()
if os.path.exists(JOIN) and '--alone' not in sys.argv:
    for first, second in ((mine, JOIN), (JOIN, mine)):
        fresh()
        tool(first, 'at', out, 'write')
        tool(second, 'at', out, 'write')
        tool(first, 'at', out, 'undo')
        tool(second, 'at', out, 'undo')
        assert same()
    print('together with wifi-join, both orders, undone in both orders: OK')
fresh()
tool(mine, 'at', out, 'write')
env = dict(os.environ, PATH=os.path.dirname(GPP) + os.pathsep + os.environ['PATH'])
subprocess.run([GPP, '-O1', '-Wall', '-Wextra', '-Wno-class-memaccess', '-static', '-I' + out, HERE + r'\webtime_test.cpp', '-o', out + r'\t.exe'], env=env, check=True)
bad = subprocess.run([out + r'\t.exe'], env=env).returncode
E, O = X + r'\BUILD\obj\EXPORT_HDRS', X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO\iokit\RELEASE'
defs = 'KERNEL KERNEL_PRIVATE XNU_KERNEL_PRIVATE PRIVATE DRIVER_PRIVATE __MACHO__=1 APPLE NeXT __APPLE_API_PRIVATE __APPLE_API_UNSTABLE ARM __arm__ ARCH_PRIVATE IOASSERT=0 BOARD_CONFIG_QSD8250_LEO ARM_BOARD_CONFIG_QSD8250_LEO'
for name in NAMES[:3]:
    cmd = [CLANG, '-target', 'armv7-apple-ios6.0', '-c', '-o', out + '\\' + name + '.o', '-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions', '-Wno-overloaded-virtual',
           '-Wno-inconsistent-missing-override', '-fno-builtin', '-nostdinc', '-O2', '-Wall', '-Wno-deprecated-register', '-Wno-undef-prefix', '-Wno-unknown-warning-option',
           '-Wno-nullability-completeness'] + ['-D' + d for d in defs.split()]
    cmd += ['-I' + O, '-include', O + r'\meta_features.h']
    cmd += ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')]
    cmd += ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + r'\iokit']
    for d in (X + r'\osfmk\libsa', X + r'\osfmk', X + r'\bsd', A):
        cmd += ['-idirafter', d]
    r = subprocess.run(cmd + ['-iquote', out, '-iquote', A, '-iquote', X + r'\iokit', out + '\\' + name], capture_output=True, text=True, cwd=A)
    bad |= r.returncode
    print('\n'.join(x for x in r.stderr.splitlines() if ' error' in x or 'warning' in x)[:3000])
    print(name, 'phone compile:', 'OK' if r.returncode == 0 else 'FAILED')
sys.exit('FAILED' if bad else print('ALL OK'))
