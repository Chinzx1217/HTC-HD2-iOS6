"""check.py   PC checks of next8, only into next8\\out. The models of next6 and next7 with one more rule: without a reset of the pads while the pixel clock runs
no line is counted. Then the phone compile of the three files. The models follow the Linux source, not a measured chip."""
import ctypes
import os
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x4000)
C = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
X = os.path.dirname(C) + r'\xnu-hd2\xnu'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
O = C + r'\next8\out'
GXX = r'E:\Tools\msys64\ucrt64\bin\g++.exe'
env = dict(os.environ, PATH=os.path.dirname(GXX) + os.pathsep + os.environ['PATH'])
bad = []


def get(p):
    with open(p, encoding='utf-8', errors='surrogateescape', newline='') as f:
        return f.read()


def put(p, t):
    with open(p, 'w', encoding='utf-8', errors='surrogateescape', newline='') as f:
        f.write(t)


def run(cmd):
    return subprocess.run(cmd, env=env, capture_output=True, text=True, errors='replace', timeout=300)


def say(name, r):
    if r.returncode:
        bad.append(name)
    print(name + ':', 'OK' if not r.returncode else 'FAILED %d\n' % r.returncode + (r.stdout + r.stderr)[-1200:], flush=True)


def sub(t, a, b):
    assert t.count(a) == 1, (t.count(a), a)
    return t.replace(a, b)


def model(t):
    t = sub(t, 'static bool running, halted;' if 'static bool running, halted;' in t else 'static bool running, halted; ', 'static bool running, halted, padsReset; static uint32_t shown() { return bad("Smask") ? vfe[6] : ~0u; }')
    t = sub(t, 'vfe[8] = vfe[1] == 0x3ff ? 1u << 9 : 0;', 'vfe[8] = vfe[1] == 0x3ff ? 1u << 9 & shown() : 0;')
    t = sub(t, ' CHECK(!vfe[6]); ', ' CHECK(!vfe[6] || bad("Smask")); ')
    t = sub(t, 'frameAt = T + 33000000; CHECK(vfeSource == 1);', 'frameAt = T + 33000000; CHECK(vfeSource == 1 || bad("Sblind") || bad("Snopclk")); if (!padsReset && !bad("Snopclk")) running = false; padsReset = false;')
    t = sub(t, 'frameAt += 33000000; bool good =', 'frameAt += 33000000; if (bad("Sthrough") && !(vfe[0x114 / 4] & 0x500)) continue; bool good =')
    t = sub(t, 'vfe[8] |= 3; continue; }', 'vfe[8] |= 3 & shown(); continue; }')
    t = sub(t, 'vfe[8] |= 0xa; if (vfe[0x24 / 4] & 2) { drawFrame(); vfe[8] |= 1u << 18; }', 'vfe[8] |= 0xa & shown(); if (vfe[0x24 / 4] & 2) { drawFrame(); if (!bad("Sless") || (vfe[0x48 / 4] & 0xfff) == 479) vfe[8] |= 1u << 18 & shown(); }')
    t = sub(t, '== 0x520 && w == words * 6 &&', '== 0x520 && w == (words + (rows == 479)) * 6 && inc == 108 && (vfe[0x4c / 4] >> 4 & 0xfff) == rows &&')
    t = sub(t, 'for (uint32_t y = 0; y < rows - ', 'if (rows == 479) rows = 480, words = 108; for (uint32_t y = 0; y < rows - ')
    t = sub(t, 'while (running && reg[0x100] == 1 && resetHigh() && T >= frameAt)', 'while (running && pclk() && T >= frameAt)')
    return sub(t, 'static void sync_() { ', 'static void sync_() { if (pad[0] & 1u << 20 && pclk() && clockOn[53]) padsReset = true; ')


NEW = r''' if (m[0] == 'N') { auto S = [](unsigned k, unsigned a) { return go(7, k << 24 | a << 8); }; mode = "S" + m.substr(1);
 if (m == "Nopclk") { mode = "Snopclk"; CHECK(go(2) == -3); quiet(); CHECK(strstr(text.c_str(), "own clock instead") && !camCounted && !strstr(text.c_str(), " start")); CHECK(go(3, goodEdges) == -3); quiet(); puts("OK"); return 0; }
 if (m == "Nset") { mode = ""; reset210 = 1; CHECK(go(5) == -3); CHECK(S('r', 2) == 0 && go(5) == 0 && reset210 == 1); CHECK(S('m', 1) == 0 && camLess && S('m', 2) == -3 && S('c', 0) == 0 && !camLess && !camUnreset); puts("OK"); return 0; }
 CHECK(go(2) == 0); quiet(); CHECK(strstr(text.c_str(), "running=1 speed=a6") && strstr(text.c_str(), "at the end of the frame: pixels=1296 lines=972"));
 CHECK(!!strstr(text.c_str(), "own clock instead") == (m == "Nblind") && !!strstr(text.c_str(), "way into the block open") == (m == "Nthrough") && camMask == (m == "Nmask") && camCounted == (m == "Nblind") && !camThrough);
 CHECK(go(3, goodEdges) == 0); quiet(); CHECK(camEdges == (int)goodEdges && camLess == (m == "Nless") && strstr(text.c_str(), "not written=0") && strstr(text.c_str(), "guard damaged=0"));
 Test t{}; t.stopAfter = 4; t.started = T; const LeoCamTaker taker = {&t, tQuit, tWants, tTake, tLight}; CHECK(cam_session(&taker) == CAM_END_CLOSED && t.done == 4); quiet(); puts("OK"); return 0; }
'''


def pc():
    at = " if (m[0] == 'S') return sessions(m);"
    old, seven = get(C + r'\next6\out\old.cpp'), get(C + r'\next7\check.py')
    seven = seven[seven.index("TEST = r'''") + 11:]
    seven = sub(seven[:seven.index("'''")], "S('r', 2, 0) == -3", "S('r', 3, 0) == -3")
    old = model(sub(old, at, NEW + seven + at))
    five = model(get(C + r'\next6\out\new.cpp'))
    five = sub(five, 'if (m == "Sblind") { mode = m; CHECK(run(3)); CHECK(S.result == LEO_CR_FAILED && S.why == LEO_CW_NO_SENSOR);',
               'if (m == "Sblind") { mode = m; CHECK(run(3)); CHECK(S.result == LEO_CR_PASSED && S.good == 1u << goodEdges); CHECK(run(4 + 16 * goodEdges)); CHECK(S.open);')
    put(O + r'\old.cpp', old)
    put(O + r'\new.cpp', five)
    for h in ('IOS6LeoCameraDevice.h', 'IOS6LeoCameraTest.h'):
        put(O + '\\' + h, get(A + '\\' + h))
    say('transport', run([GXX.replace('g++', 'gcc'), '-w', '-O1', '-iquote', O, '-iquote', A, '-I' + A, '-c', O + r'\leo_touch_transport.c', '-o', O + r'\t.o']))
    inc = ['-iquote', O, '-iquote', A, '-iquote', C + r'\next', '-I' + O, '-I' + A, '-I' + C + r'\next\kernel']
    for n in ('old', 'new'):
        say('compile ' + n, run([GXX, '-std=c++17', '-O1', '-static', *inc, O + '\\' + n + '.cpp', O + r'\t.o', '-o', O + '\\' + n + '.exe']))
    # the same model with the header of next7: it must fail, otherwise the new rule tests nothing
    os.makedirs(O + r'\before', exist_ok=True)                        # in its own folder: a quoted include looks beside the source first
    put(O + r'\before\before.cpp', old.replace(NEW, ''))
    say('compile before', run([GXX, '-std=c++17', '-O1', '-static', '-iquote', C + r'\next7\out', '-iquote', A, '-iquote', C + r'\next', '-I' + A, '-I' + C + r'\next\kernel', O + r'\before\before.cpp', O + r'\t.o', '-o', O + r'\before.exe']))
    r = run([O + r'\before.exe', 'normal'])
    print('next7 fails the new pad rule:', 'OK' if r.returncode else 'FAILED', (r.stdout + r.stderr).strip()[-120:], flush=True)
    if not r.returncode:
        bad.append('before')
    for m in ('normal', 'evt4', 'nack', 'finger', 'dead', 'pin', 'vfeclock', 'nohalt', 'nomem', 'short', 'overrun', 'Sclosed', 'Sgone', 'Snoframes', 'Sfault', 'Sstuck', 'Srail', 'Snopclk', 'Sclkbit',
              'Sclamp', 'Sison', 'Sfinger', 'set', 'Nopclk', 'Nset', 'Nblind', 'Nmask', 'Nthrough', 'Nless'):
        say('camera ' + m, run([O + r'\old.exe', m]))
    for m in ('normal', 'full', 'nocard', 'badcard', 'nothread', 'dead', 'Sclamp', 'Sison', 'freeze', 'Snopclk', 'Srail', 'nohalt', 'dark', 'nomem', 'short', 'overrun', 'leave', 'Sreset', 'SresetArg',
              'Sblind', 'Slines', 'Slost', 'Snosource', 'Sfinger'):
        say('page ' + m, run([O + r'\new.exe', m]))


def phone(n):
    E, B = X + r'\BUILD\obj\EXPORT_HDRS', X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO\iokit\RELEASE'
    clang = re.search(r"CLANG = r'([^']+)'", get(C + r'\next6\check.py')).group(1)
    defs = re.search(r"DEFS = '([^']+)'", get(C + r'\next2\check.py')).group(1).split()
    lang = ['-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions'] if n.endswith('cpp') else ['-x', 'c']
    cmd = [clang, '-target', 'armv7-apple-ios6.0', '-c', *lang, '-w', '-fno-builtin', '-nostdinc', '-O2'] + ['-D' + d for d in defs]
    cmd += ['-I' + B, '-include', B + r'\meta_features.h', '-iquote', O, '-iquote', A]
    cmd += ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')] + ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + r'\iokit']
    for d in (X + r'\osfmk\libsa', X + r'\osfmk', X + r'\security', X, A):
        cmd += ['-idirafter', d]
    f = O + '\\' + n
    t = get(f if os.path.exists(f) else A + '\\' + n)
    t = re.sub(r'#include "((?:\.\./)+[^"]+)"', lambda m: '#include "%s"' % os.path.normpath(os.path.join(A, m.group(1))).replace('\\', '/'), t)
    put(O + '\\phone_' + n, t)
    return n, run(cmd + [O + '\\phone_' + n, '-o', O + '\\' + n + '.o'])


if sys.argv[1:] != ['phone']:
    pc()
if sys.argv[1:] != ['pc']:
    with ThreadPoolExecutor(3) as e:
        for n, r in e.map(phone, ('IOS7LeoHIDTouch.cpp', 'IOS6LeoUSBSerial.cpp', 'leo_touch_transport.c')):
            say('phone compile ' + n, r)
    if b'own clock instead' not in open(O + r'\IOS7LeoHIDTouch.cpp.o', 'rb').read():
        bad.append('the old header was compiled')
print('FAILED: %s' % bad if bad else 'ALL CHECKS OK')
sys.exit(bool(bad))