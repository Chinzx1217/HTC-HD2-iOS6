"""check.py [pc | phone]   PC checks of next9, only into next9\\out: the models of next8 with the new faults, then the phone compile of the two sources."""
import ctypes
import os
import re
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
C = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.path.dirname(C)
X = W + r'\xnu-hd2\xnu'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
O = C + r'\next9\out'
GXX = r'E:\Tools\msys64\ucrt64\bin\g++.exe'
env = dict(os.environ, PATH=os.path.dirname(GXX) + os.pathsep + os.environ['PATH'])
bad = []


def get(p):
    with open(p, encoding='utf-8', errors='surrogateescape', newline='') as f:
        return f.read()


def put(p, t):
    with open(p, 'w', encoding='utf-8', errors='surrogateescape', newline='') as f:
        f.write(t)


def run(cmd, **k):
    return subprocess.run(cmd, env=env, capture_output=True, text=True, errors='replace', timeout=600, creationflags=0x40, **k)


def say(name, r):
    if r.returncode:
        bad.append(name)
    print(name + ':', 'OK' if not r.returncode else 'FAILED %d\n' % r.returncode + (r.stdout + r.stderr)[-1500:], flush=True)


def sub(t, a, b):
    assert t.count(a) == 1, (t.count(a), a)
    return t.replace(a, b)


def both(t):
    t = sub(t, 'static uint32_t reset210; static bool pclk() { return ', 'static bool gone; static int fastArg = 1; static uint32_t reset210; static bool pclk() { return !gone && ')
    t = sub(t, "(reg[0x100] == 1 && resetHigh() && !bad(\"Snopclk\") ? noise & 0x7000", "(pclk() ? noise & 0x7000")
    t = sub(t, 'CHECK(!strcmp(n, "leo_camera"));', 'if (!strcmp(n, "leo_camera_fast")) { *(int *)o = fastArg; return true; } CHECK(!strcmp(n, "leo_camera"));')
    t = sub(t, 'vfe[8] |= 0xa & shown(); if (vfe[0x24', 'vfe[8] |= 0xa & shown(); if (bad("Soverall")) vfe[8] |= 1u << 20; if (vfe[0x24')
    return t


def pc():
    old = both(get(C + r'\next8\out\old.cpp'))
    old = sub(old, 'if (t->done == 3 && bad("Snoframes")) reg[0x100] = 0; if (t->done == 3 && bad("Sfault")) vfe[8] |= 1u << 20; return; }',
              '''if (t->done == 3) { if (bad("Sgap")) reg[0x100] = 0; if (bad("Snoframes")) gone = true; if (bad("Sfault")) vfe[8] |= 1u << 30; if (bad("Sover")) vfe[8] |= 1u << 20;
 if (bad("Sguard")) { camLiveVa[1][CAM_ROW * CAM_H + 16] = 1; vfe[8] |= 1u << 31; } if (bad("Saddr")) { vfe[0x40 / 4] += 4096; vfe[8] |= 1u << 31; } } return; }''')
    old = sub(old, 'm == "Sstuck" ? 6 : 0;', 'm == "Sstuck" || m == "Sslow" ? 6 : m == "Sgap" || m == "Sfault" || m == "Sover" ? 10 : 0; if (m == "Sslow") fastArg = 0;')
    old = sub(old, 'if (m == "Sclosed") { CHECK(', 'CHECK(camLast.magic == CAM_LAST_MAGIC && camLast.why == why && camLast.pictures == t.done); CHECK(camLiveCached == (m != "Sslow") || !camLive[0]); if (m == "Sclosed" || m == "Sslow") { CHECK(!camLast.blockStarts && camLast.wholeStarts == 1 && !camLast.dropped);  CHECK(')
    old = sub(old, ' else if (m == "Sfault") CHECK(why == CAM_END_FAULT && t.done == 3);\n', r''' else if (m == "Sfault") CHECK(why == CAM_END_CLOSED && t.done == 10 && camLast.errors == 1 && camLast.blockStarts == 1 && camLast.wholeStarts == 1);
 else if (m == "Sover") CHECK(why == CAM_END_CLOSED && t.done == 10 && camLast.overflows == 1 && camLast.dropped == 2 && !camLast.blockStarts && camLast.wholeStarts == 1);
 else if (m == "Sgap") CHECK(why == CAM_END_CLOSED && t.done == 10 && camLast.wholeStarts == 2);
 else if (m == "Soverall") CHECK(why == CAM_END_FAULT && !t.done && camLast.wholeStarts == 2 && camLast.blockStarts == 2 && took < 5);
 else if (m == "Sguard" || m == "Saddr") { CHECK(why == CAM_END_FAULT && t.done == 3 && camLast.errors == 1 && !camLast.blockStarts && camLast.wholeStarts == 1 && camStuck); CHECK(cam_session(&taker) == CAM_END_STUCK); quiet(); }
''')
    new = both(get(C + r'\next8\out\new.cpp'))
    new = sub(new, 'CHECK(S.stopped == LEO_CS_APP && !S.open);        // it stood still in the app', '''CHECK(S.stopped == LEO_CS_APP && !S.open);
 { camLast.magic = CAM_LAST_MAGIC; camLast.pictures = 77; CHECK(ct_write()); memset(&camLast, 0, sizeof camLast); restart(); look(); CHECK(camLast.pictures == 77 && !vfeTouches && clockOn[41] == false && clockOn[40] == false); }''')
    put(O + r'\old.cpp', old)
    put(O + r'\new.cpp', new)
    put(O + r'\IOS6LeoCameraDevice.h', get(A + r'\IOS6LeoCameraDevice.h'))
    say('transport', run([GXX.replace('g++', 'gcc'), '-w', '-O1', '-iquote', A, '-c', A + r'\leo_touch_transport.c', '-o', O + r'\t.o']))
    inc = ['-iquote', O, '-iquote', A, '-iquote', C + r'\next', '-I' + O, '-I' + A, '-I' + C + r'\next\kernel']
    for n in ('old', 'new'):
        say('compile ' + n, run([GXX, '-std=c++17', '-O1', '-static', *inc, O + '\\' + n + '.cpp', O + r'\t.o', '-o', O + '\\' + n + '.exe']))
    for m in ('normal', 'evt4', 'nack', 'finger', 'dead', 'pin', 'vfeclock', 'nohalt', 'nomem', 'short', 'overrun', 'Sclosed', 'Sslow', 'Sgone', 'Snoframes', 'Sgap', 'Sfault', 'Sover', 'Soverall', 'Sguard', 'Saddr', 'Sstuck',
              'Srail', 'Snopclk', 'Sclkbit', 'Sclamp', 'Sison', 'Sfinger', 'set', 'Nopclk', 'Nset', 'Nblind', 'Nmask', 'Nthrough', 'Nless'):
        say('camera ' + m, run([O + r'\old.exe', m]))
    for m in ('normal', 'full', 'nocard', 'badcard', 'nothread', 'dead', 'Sclamp', 'Sison', 'freeze', 'Snopclk', 'Srail', 'nohalt', 'dark', 'nomem', 'short', 'overrun', 'leave', 'Sreset', 'SresetArg',
              'Sblind', 'Slines', 'Slost', 'Snosource', 'Sfinger'):
        say('page ' + m, run([O + r'\new.exe', m]))


def phone():
    E, B = X + r'\BUILD\obj\EXPORT_HDRS', X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO\iokit\RELEASE'
    clang = re.search(r"CLANG = r'([^']+)'", get(C + r'\next6\check.py')).group(1)
    defs = re.search(r"DEFS = '([^']+)'", get(C + r'\next2\check.py')).group(1).split()
    cmd = [clang, '-target', 'armv7-apple-ios6.0', '-c', '-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions', '-w', '-fno-builtin', '-nostdinc', '-O2'] + ['-D' + d for d in defs]
    cmd += ['-I' + B, '-include', B + r'\meta_features.h', '-iquote', O, '-iquote', A]
    cmd += ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')] + ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + r'\iokit']
    for d in (X + r'\osfmk\libsa', X + r'\osfmk', X + r'\security', X, A):
        cmd += ['-idirafter', d]
    n = 'IOS7LeoHIDTouch.cpp'
    t = re.sub(r'#include "((?:\.\./)+[^"]+)"', lambda m: '#include "%s"' % os.path.normpath(os.path.join(A, m.group(1))).replace('\\', '/'), get(A + '\\' + n))
    put(O + '\\phone_' + n, t)
    say('phone compile ' + n, run(cmd + [O + '\\phone_' + n, '-o', O + '\\' + n + '.o']))
    b = open(O + '\\' + n + '.o', 'rb').read()
    for w in (b'leo_camera_fast', b'everything once more', b'whole starts=%u'):
        if w not in b:
            bad.append('not in the object: %r' % w)


def undo():
    sys.path.insert(0, C + r'\next9')
    import apply as ap
    now = ap.texts(False)
    was, ap.read = ap.read, lambda p: now[p]
    back = ap.texts(True)
    if any(back[p] != was(p) for p in now):
        bad.append('undo')
    print('undo gives the same bytes:', 'FAILED' if 'undo' in bad else 'OK')


undo()
if sys.argv[1:] != ['phone']:
    pc()
if sys.argv[1:] != ['pc']:
    phone()
print('FAILED: %s' % bad if bad else 'ALL CHECKS OK')
sys.exit(bool(bad))