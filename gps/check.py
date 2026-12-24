"""check.py SCRATCH-DIR [LOCATIOND]   phone compile of the changed kernel files as they would be after apply.py, the undo round trip,
gps_test.cpp and the old modem_test.cpp on this PC; with LOCATIOND (a copy from the phone's file system) also Apple's own parser on
the lines our kernel would give it. Writes only into SCRATCH-DIR, idle, one program at a time."""
import os
import re
import subprocess
import sys

sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, H)
import apply  # noqa: E402

W, out = os.path.dirname(H), os.path.abspath(sys.argv[1])
X, A = W + r'\xnu-hd2\xnu', apply.A.rstrip('\\')
E, O = X + r'\BUILD\obj\EXPORT_HDRS', X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO\iokit\RELEASE'
CLANG = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe'
GXX = r'E:\Tools\msys64\ucrt64\bin\g++.exe'
IDLE = subprocess.IDLE_PRIORITY_CLASS
apply.main(['out', out])
texts = apply.build(False)
for path, old, new in reversed(apply.EDITS):
    a, b = new.encode(), old.encode()
    assert texts[path].count(a) == 1, (path, old[:60])
    texts[path] = texts[path].replace(a, b)
assert all(open(p, 'rb').read() == t for p, t in texts.items())
print('undo round trip: OK')
defs = 'KERNEL KERNEL_PRIVATE XNU_KERNEL_PRIVATE PRIVATE DRIVER_PRIVATE __MACHO__=1 APPLE NeXT __APPLE_API_PRIVATE __APPLE_API_UNSTABLE ARM __arm__ ARCH_PRIVATE IOASSERT=0 BOARD_CONFIG_QSD8250_LEO ARM_BOARD_CONFIG_QSD8250_LEO'
bad = 0
for name in ('IOS6LeoAudio.cpp', 'IOS6LeoBluetooth.cpp', 'IOS6LeoUSBSerial.cpp'):
    cmd = [CLANG, '-target', 'armv7-apple-ios6.0', '-c', '-o', out + '\\' + name + '.o', '-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions',
           '-Wno-overloaded-virtual', '-Wno-inconsistent-missing-override', '-fno-builtin', '-nostdinc', '-O2', '-Wall',
           '-Wno-deprecated-register', '-Wno-unknown-warning-option', '-Wno-nullability-completeness'] + ['-D' + d for d in defs.split()]
    cmd += ['-I' + O, '-include', O + r'\meta_features.h']
    cmd += ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')]
    cmd += ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + r'\iokit']
    for d in (X + r'\osfmk\libsa', X + r'\osfmk', A):
        cmd += ['-idirafter', d]
    r = subprocess.run(cmd + ['-iquote', out, '-iquote', A, out + '\\' + name], capture_output=True, text=True, creationflags=IDLE)
    print('\n'.join(x for x in r.stderr.splitlines() if ' error' in x or (re.search('GPS|gps|Modem', x) and 'warning' in x))[:3000])
    print(name, 'phone compile:', 'OK' if r.returncode == 0 else 'FAILED')
    bad |= r.returncode

# the SMD / RPC part of the patched file, as in modem\check.py
t = open(out + r'\IOS6LeoAudio.cpp', encoding='utf-8').read().replace('\r\n', '\n')
part = t[t.index('#define ALOG('):t.index('/* Test only, leo_rr_bye=1.')]
part = part.replace('static uint64_t now_ns(void){', 'static uint64_t unused_now(void){', 1).replace('(absolutetime_to_nanoseconds)(mach_absolute_time(),&ns);', '')
part = part.replace('__asm__ __volatile__("dsb sy":::"memory");', '') + 'static void rr_restart(void){}\n'
open(out + r'\audio_part.inc', 'w').write('#define LEO_AUDIO_F_V1_FIFO 64\n#define LEO_AUDIO_F_HELLO_RX 2\n#define LEO_AUDIO_F_PMIC_SERVER 4\n' + part)
env = dict(os.environ, PATH=os.path.dirname(GXX) + os.pathsep + os.environ['PATH'])
for src, exe, modes in ((H + r'\gps_test.cpp', out + r'\gps_test.exe', 'normal moving off busy hdop void guess late full never nogps restart disabled modem1'),
                        (W + r'\modem\modem_test.cpp', out + r'\modem_test.exe', 'normal off nosim nogps stop dead disabled')):
    subprocess.run([GXX, '-std=c++17', '-static', '-Wall', '-Wno-unused', '-Wno-format-truncation', '-I' + out, '-I' + W + r'\modem', src, '-o', exe], env=env, check=True, creationflags=IDLE)
    for arg in modes.split():
        print('=====', os.path.basename(exe), arg)
        r = subprocess.run([exe, arg, out + '\\lines-' + arg + '.txt'], env=env, creationflags=IDLE, capture_output=True, text=True)
        print(r.stdout if r.returncode or (arg == 'normal' and 'gps_test' in exe) else r.stdout[-8:].strip())
        bad |= r.returncode
if len(sys.argv) > 2:
    for arg in ('normal', 'moving'):
        r = subprocess.run([sys.executable, '-I', '-B', H + r'\apple_parser.py', sys.argv[2], out + '\\lines-' + arg + '.txt'], capture_output=True, text=True, creationflags=IDLE)
        rows = r.stdout.splitlines()
        places = [x for x in rows if '$GPGGA' in x]
        ok = r.returncode == 0 and len(places) > 5 and all(x.startswith('1  lat 1.033350 lon 3.06') and 'alt 12.3' in x for x in places)
        if arg == 'moving':
            ok &= all('speed 5.14 course 90.5' in x for x in places)
        print('Apple\'s parser,', arg, ':', len(places), 'positions', 'OK' if ok else 'FAILED\n' + r.stdout + r.stderr[-800:])
        print('  ' + (places or ['-'])[0])
        bad |= not ok
sys.exit('FAILED' if bad else print('ALL TESTS OK'))
