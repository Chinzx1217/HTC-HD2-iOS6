"""check.py SCRATCH-DIR [pc|phone]   before apply only: undo round trip, cell_test.cpp on this PC (every scenario), the old modem test on the changed
IOS6LeoModem.h and, the phone compile of the changed files; `pc` or `phone` = only that half. Writes only into SCRATCH-DIR. Idle priority, one compiler at a time."""
import ctypes
import os
import re
import shlex
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
ctypes.windll.kernel32.SetErrorMode(0x8003)  # a crashing test opens no window; the test programs inherit it
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
W, out = os.path.dirname(os.path.dirname(HERE)), os.path.abspath(sys.argv[1])
os.makedirs(out, exist_ok=True)
sys.path.insert(0, HERE)
import apply  # noqa: E402

new = apply.change({}, False)
assert all(open(p, 'rb').read() == t for p, t in apply.change(dict(new), True).items())
print('undo round trip: OK', flush=True)
for p, t in list(new.items()) + [(n, open(s, 'rb').read()) for n, s in apply.NEW]:
    with open(os.path.join(out, os.path.basename(p)), 'wb') as f:
        f.write(t)

BIN = r'E:\Tools\msys64\ucrt64\bin'
env = dict(os.environ, PATH=BIN + os.pathsep + os.environ['PATH'])
t = open(out + r'\IOS6LeoAudio.cpp', encoding='utf-8').read().replace('\r\n', '\n')
part = t[t.index('#define ALOG('):t.index('/* Test only, leo_rr_bye=1.')]
part = part.replace('static uint64_t now_ns(void){', 'static uint64_t unused_now(void){', 1).replace('(absolutetime_to_nanoseconds)(mach_absolute_time(),&ns);', '')
part = part.replace('__asm__ __volatile__("dsb sy":::"memory");', '') + 'static void rr_restart(void){}\n'
with open(out + r'\audio_part.inc', 'w') as f:
    f.write('#define LEO_AUDIO_F_V1_FIFO 64\n#define LEO_AUDIO_F_HELLO_RX 2\n#define LEO_AUDIO_F_PMIC_SERVER 4\n' + part)
os.makedirs(out + r'\libkern\crypto', exist_ok=True)
open(out + r'\libkern\crypto\md5.h', 'w').close()
failed = 0
SCENES = ('absent ask normal packets slow short nooptions vj pap chap mschap nodns latedns mute noise impatient radio off0 '
          'dead nosim pin roaming refuse nochannel badlogin silent noaddress').split()
for src, exe, args in () if sys.argv[2:] == ['phone'] else ((HERE + r'\cell_test.cpp', 'cell_test.exe', SCENES),
                       (W + r'\modem\modem_test.cpp', 'modem_test.exe', 'normal off nosim nogps stop dead disabled'.split())):
    subprocess.run([BIN + r'\g++.exe', '-std=c++17', '-O1', '-static', '-Wall', '-Wno-unused', '-Wno-misleading-indentation', '-DOSMemoryBarrier()=', '-I' + out, '-idirafter', apply.A.rstrip('\\'), src, '-o', out + '\\' + exe], env=env, check=True)
    for arg in args:
        try:
            r = subprocess.run([out + '\\' + exe, arg], env=env, capture_output=True, text=True, timeout=300)
            bad, text = r.returncode or not r.stdout.rstrip().endswith('PASSED'), r.stdout
        except subprocess.TimeoutExpired:
            bad, text = 1, 'TIMEOUT'
        failed |= bool(bad)
        print(exe, arg, 'FAILED\n' + text[-3000:] if bad else 'passed', flush=True)

if sys.argv[2:] != ['pc']:
    X, E = apply.X, apply.X + r'\BUILD\obj\EXPORT_HDRS'
    CLANG = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe'
    defs = ('KERNEL KERNEL_PRIVATE XNU_KERNEL_PRIVATE PRIVATE DRIVER_PRIVATE __MACHO__=1 APPLE NeXT __APPLE_API_PRIVATE __APPLE_API_UNSTABLE ARM '
            '__arm__ ARCH_PRIVATE IOASSERT=0 BOARD_CONFIG_QSD8250_LEO ARM_BOARD_CONFIG_QSD8250_LEO').split()
    for name in ('IOS6LeoAudio.cpp', 'IOS6LeoUSBSerial.cpp', 'kern_exec.c'):
        kind = 'bsd' if name.endswith('.c') else 'iokit'
        O = X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO' + '\\' + kind + r'\RELEASE'
        lang = ['-x', 'c', '-std=gnu99', '-DBSD_KERNEL_PRIVATE', '-DBSD_BUILD', '-Darm', '-D__ARM__', '-Wno-incompatible-library-redeclaration'] if kind == 'bsd' else ['-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions',
                                                                 '-Wno-overloaded-virtual', '-Wno-inconsistent-missing-override']
        cmd = [CLANG, '-target', 'armv7-apple-ios6.0', '-c', '-o', out + '\\' + name + '.o'] + lang
        cmd += ['-fno-builtin', '-nostdinc', '-O2', '-Wall', '-Wno-deprecated-register', '-Wno-undef-prefix', '-Wno-unknown-warning-option',
                '-Wno-nullability-completeness'] + ['-D' + d for d in defs]
        if kind == 'bsd':
            m = re.search(r'^IDENT=(.*)', open(O + r'\Makefile').read(), re.M)
            cmd += shlex.split(m.group(1).replace('\\"', '"')) if m else []
        cmd += ['-I' + O, '-include', O + r'\meta_features.h'] + (['-I' + X + r'\bsd'] if kind == 'bsd' else [])
        cmd += ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')]
        cmd += ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + r'\iokit']
        for d in (X + r'\osfmk\libsa', X + r'\osfmk', X + r'\libkern', X + r'\bsd', apply.A.rstrip('\\'), X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO\osfmk\RELEASE'):
            cmd += ['-idirafter', d]
        here = X + r'\bsd\kern' if kind == 'bsd' else apply.A.rstrip('\\')
        # libkern\crypto\md5.h of the PC test must not hide the real one: it is only reachable with -I, which the phone compile does not get
        r = subprocess.run(cmd + ['-iquote', out, '-iquote', here, out + '\\' + name], capture_output=True, text=True, encoding='utf-8', errors='replace')
        failed |= r.returncode
        print('\n'.join(x for x in r.stderr.splitlines() if ' error' in x or ('warning' in x and re.search('[Cc]ell', x)))[:4000])
        print(name, 'phone compile:', 'OK' if r.returncode == 0 else 'FAILED', flush=True)
sys.exit('FAILED' if failed else print('ALL OK'))
