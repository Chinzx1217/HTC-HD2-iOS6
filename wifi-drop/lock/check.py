"""check.py SCRATCH-DIR   lock_test.c on this PC, the undo round trip, and a syntax check of the phone files as they would
be after apply.py (nothing is built). Needs hold and fix in the tree. Writes only into SCRATCH-DIR, idle priority."""
import ctypes
import os
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.windll.kernel32.GetCurrentProcess(), 0x40)
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import apply  # noqa: E402

out, W, A = os.path.abspath(sys.argv[1]), apply.W, apply.A
X, T = W + r'\xnu-hd2\xnu', W + r'\xnu-hd2\tools\wifi-tests'
CLANG = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe'
GCC = r'E:\Tools\msys64\ucrt64\bin\gcc.exe'
os.makedirs(out, exist_ok=True)


def read(p):
    with open(p, 'rb') as f:
        return f.read()


def put(name, data):
    with open(os.path.join(out, name), 'wb') as f:
        f.write(data)


if b'leo_wifi_lock.h' in read(apply.WIFI):
    texts = {p: read(p) for p in (apply.WIFI, apply.STANDBY)}
    apply.build(True)
    print('already in the tree; undo would find all places')
else:
    texts = apply.build(False)
    assert all(read(p) == t for p, t in apply.build(True, texts).items())
    print('undo round trip: OK')
for p, t in texts.items():
    put(os.path.basename(p), t)
put(apply.HEADER, read(os.path.join(HERE, apply.HEADER)))

fixture = read(T + r'\association_fixture.c').decode()
for a, b in (('int main(int argc,char **argv){', 'int association_main(int argc,char **argv){'),
             ('else if(cmd==23U){out[0]=2;out[5]=wrong_bssid?8:9;size=6;}',
              'else if(cmd==23U){if(!ap_attached){store32(out+12,0xffffffefU);store32(out,cmd);store32(out+8,flags|1U);wire_frame(0,out,16);return 1;}'
              'out[0]=2;out[5]=(uint8_t)ap_mac;size=6;}')):
    assert fixture.count(a) == 1, a
    fixture = fixture.replace(a, b)
put('fixture.inc', fixture.encode())
session = read(T + r'\session_fixture.c').decode()
assert session.count('bf_receive[9]=64;') == 1
put('session_fixture.c', session.replace('bf_receive[9]=64;', 'bf_receive[9]=(uint8_t)(bf_send[4]+33U);').encode())
helpers = read(os.path.dirname(HERE) + r'\hold\hold_test.c').decode().split('int main(void)')[0]
mark = "/* CUT: check.py puts the helpers of hold_test.c here */"
test = read(HERE + r'\lock_test.c').decode()
assert test.count(mark) == 1
put('lock_test.c', test.replace(mark, helpers).encode())
env = dict(os.environ, PATH=os.path.dirname(GCC) + os.pathsep + os.environ['PATH'])
subprocess.run([GCC, '-std=gnu99', '-O2', '-Wall', '-Wextra', '-Wno-misleading-indentation', '-Darm=1', '-static', '-I' + out, '-I' + T, '-I' + A,
                out + r'\lock_test.c', A + 'leo_wifi_sdio.c', A + 'leo_wifi_download.c', '-o', out + r'\lock_test.exe'], env=env, check=True)
failed = subprocess.run([out + r'\lock_test.exe'], env=env).returncode

E, O = X + r'\BUILD\obj\EXPORT_HDRS', X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO\iokit\RELEASE'
defs = 'KERNEL KERNEL_PRIVATE XNU_KERNEL_PRIVATE PRIVATE DRIVER_PRIVATE __MACHO__=1 APPLE NeXT __APPLE_API_PRIVATE __APPLE_API_UNSTABLE ARM __arm__ ARCH_PRIVATE IOASSERT=0 BOARD_CONFIG_QSD8250_LEO ARM_BOARD_CONFIG_QSD8250_LEO'
users = [n for n in os.listdir(A) if n.endswith('.cpp') and b'#include "IOS6LeoStandby.h"' in read(A + n)]
print('IOS6LeoStandby.h is included by', users)
assert len(users) == 1
put(users[0], read(A + users[0]))
for name in ['IOS6LeoWiFiController.cpp'] + users:
    cmd = [CLANG, '-target', 'armv7-apple-ios6.0', '-fsyntax-only', '-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions',
           '-Wno-overloaded-virtual', '-Wno-inconsistent-missing-override', '-fno-builtin', '-nostdinc', '-O2', '-Wall', '-Wno-deprecated-register',
           '-Wno-undef-prefix', '-Wno-unknown-warning-option', '-Wno-nullability-completeness'] + ['-D' + d for d in defs.split()]
    cmd += ['-I' + O, '-include', O + r'\meta_features.h']
    cmd += ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')]
    cmd += ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + r'\iokit']
    for d in (X + r'\osfmk\libsa', X + r'\osfmk', X + r'\bsd', A):
        cmd += ['-idirafter', d]
    r = subprocess.run(cmd + ['-iquote', out, '-iquote', X + r'\iokit', '-iquote', A, out + '\\' + name], capture_output=True, text=True)
    failed |= r.returncode
    print('\n'.join(x for x in r.stderr.splitlines() if ' error' in x or 'warning' in x)[:3000])
    print(name, 'phone syntax:', 'OK' if r.returncode == 0 else 'FAILED')
sys.exit('FAILED' if failed else print('ALL OK'))
