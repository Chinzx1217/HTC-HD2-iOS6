"""check.py   PC checks of next7 ("camera set"), only into next7\\out: model runs, phone compile of the two files. Leaves full.txt = a made-up dump."""
import ctypes
import os
import re
import subprocess
from concurrent.futures import ThreadPoolExecutor

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x4000)
C = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.path.dirname(C)
X = W + r'\xnu-hd2\xnu'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
O7 = C + r'\next7\out'
GXX = r'E:\Tools\msys64\ucrt64\bin\g++.exe'
env = dict(os.environ, PATH=os.path.dirname(GXX) + os.pathsep + os.environ['PATH'])


def get(p):
    with open(p, encoding='utf-8', errors='surrogateescape', newline='') as f:
        return f.read()


def put(p, t):
    with open(p, 'w', encoding='utf-8', errors='surrogateescape', newline='') as f:
        f.write(t)


def run(cmd):
    return subprocess.run(cmd, env=env, capture_output=True, text=True, errors='replace', timeout=900)


TEST = r''' if (m == "set") { auto S = [](unsigned k, unsigned a, unsigned b) { return go(7, k << 24 | a << 8 | b); };
 CHECK(go(2) == 0 && go(3, goodEdges) == 0 && camEdges == (int)goodEdges); unsigned w0 = writes; unsigned v0 = vfeTouches;
 CHECK(go(7) == 0 && camEdges == (int)goodEdges && strstr(text.c_str(), "w=1296 h=972 t=0 r=0"));
 CHECK(S('s', 0x0307, 0xa7) == -3 && S('s', 0x0305, 1) == -3 && S('s', 0x0306, 1) == -3 && S('s', 0x0301, 1) == -3 && S('s', 0x0100, 1) == -3 && S('s', 0x3131, 1) == -3 && S('w', 646, 0) == -3 && S('w', 3000, 0) == -3 && S('h', 479, 0) == -3 && S('t', 501, 0) == -3 && S('r', 2, 0) == -3 && S(0xff, 0, 0) == -3 && S('x', 1, 0) == -3);
 CHECK(camEdges == (int)goodEdges && !camOwns && writes == w0 && vfeTouches == v0);
 CHECK(S('w', 1290, 0) == 0 && S('h', 960, 0) == 0 && S('t', 100, 0) == 0 && S('s', 0x0307, 0x53) == 0 && S('s', 0x0381, 2) == 0 && S('s', 0x0381, 1) == 0 && S('s', 0x0601, 1) == -3 && camOwns == 2 && camEdges == -1);
 CHECK(go(2) == 0); quiet(); CHECK(reg[0x307] == 0x53 && reg[0x381] == 1 && vfe[0x11c / 4] == (1290u | 960u << 16)); CHECK(go(3, goodEdges) == 0); quiet(); CHECK(camEdges == (int)goodEdges);
 { unsigned x = vfe[0x120 / 4], y = vfe[0x124 / 4]; CHECK((x & 0xffff) - (x >> 16) == 647 && (y & 0xffff) - (y >> 16) == 479 && !(x >> 16 & 1) && !(y >> 16 & 1)); }
 for (unsigned r = 0x340; r < 0x34a; r++) CHECK(S('s', r, 0) == 0); CHECK(camOwns == 12 && S('s', 0x34a, 0) == -3);
 reset210 = 0x31; CHECK(S('c', 0, 0) == 0 && !camOwns && go(5) == -3 && S('r', 1, 0) == 0); resetArg = 1; CHECK(go(5) == 0 && reset210 == 0x31); CHECK(go(2) == 0 && reset210 == 0x31); quiet(); puts("OK"); return 0; }
'''


def pc():
    t, at = get(C + r'\next6\out\old.cpp'), " if (m[0] == 'S') return sessions(m);"
    assert t.count(at) == 1
    put(O7 + r'\set.cpp', t.replace(at, TEST + at))
    inc = []
    for p in (O7, C + r'\next6\out', A, C + r'\next'):
        inc += ['-iquote', p]
    r = run([GXX, '-std=c++17', '-O0', '-static', *inc, '-I' + O7, '-I' + C + r'\next6\out', '-I' + A, '-I' + C + r'\next\kernel', O7 + r'\set.cpp', C + r'\next6\out\t.o', '-o', O7 + r'\set.exe'])
    o = 'pc compile %d %s\n' % (r.returncode, r.stderr[-1500:])
    if not r.returncode:
        for m in (['set'], ['evt4'], ['Sfinger'], ['Sclosed'], ['nohalt'], ['Snopclk'], ['normal', O7 + r'\dump.txt', O7 + r'\full.txt']):
            q = run([O7 + r'\set.exe', *m])
            o += '%s: %s\n' % (m[0], 'OK' if not q.returncode else 'FAILED ' + (q.stdout + q.stderr)[-400:])
    return o


def phone(n):
    E, B = X + r'\BUILD\obj\EXPORT_HDRS', X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO'
    O = B + r'\iokit\RELEASE'
    clang = re.search(r"CLANG = r'([^']+)'", get(C + r'\next6\check.py')).group(1)
    defs = re.search(r"DEFS = '([^']+)'", get(C + r'\next2\check.py')).group(1).split()
    cmd = [clang, '-target', 'armv7-apple-ios6.0', '-c', '-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions', '-w', '-fno-builtin', '-nostdinc', '-O2'] + ['-D' + d for d in defs]
    cmd += ['-I' + O, '-include', O + r'\meta_features.h', '-iquote', O7, '-iquote', A]
    cmd += ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')] + ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + r'\iokit']
    for d in (X + r'\osfmk\libsa', X + r'\osfmk', X + r'\security', X, A):
        cmd += ['-idirafter', d]
    f = O7 + '\\' + n
    t = get(f if os.path.exists(f) and 'Serial' in n else A + '\\' + n)
    # includes that go up from the driver's folder: as whole paths, because this copy lies somewhere else
    t = re.sub(r'#include "((?:\.\./)+[^"]+)"', lambda m: '#include "%s"' % os.path.normpath(os.path.join(A, m.group(1))).replace('\\', '/'), t)
    put(O7 + '\\phone_' + n, t)
    r = run(cmd + [O7 + '\\phone_' + n, '-o', O7 + '\\' + n + '.o'])
    return 'phone compile %s: %s\n' % (n, 'OK' if not r.returncode else 'FAILED ' + r.stderr[:1500])


for h in ('IOS6LeoCameraDevice.h', 'IOS6LeoCameraTest.h'):
    put(O7 + '\\' + h, get(A + '\\' + h))
with ThreadPoolExecutor(3) as e:
    for job in [e.submit(pc), e.submit(phone, 'IOS7LeoHIDTouch.cpp'), e.submit(phone, 'IOS6LeoUSBSerial.cpp')]:
        print(job.result(), flush=True)
