"""check.py [pc | phone]   PC checks of next6, only into next6\\out. The models of next4 and next5 with one more rule: a register access to the picture
block without a running clock behind it, or while it is held in reset, counts as "the phone stands still" and fails the test."""
import ctypes
import importlib.util
import os
import re
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x4000)
N = os.path.dirname(os.path.abspath(__file__))
C = os.path.dirname(N)
W = os.path.dirname(C)
X, out = W + r'\xnu-hd2\xnu', N + r'\out'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
GXX = r'E:\Tools\msys64\ucrt64\bin\g++.exe'
CLANG = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe'
env = dict(os.environ, PATH=os.path.dirname(GXX) + os.pathsep + os.environ['PATH'])
bad = 0


def say(name, r):
    global bad
    bad |= r.returncode != 0
    print(name + ':', 'OK' if not r.returncode else 'FAILED\n' + (r.stdout + r.stderr)[-1500:], flush=True)


def run(cmd):
    return subprocess.run(cmd, env=env, capture_output=True, text=True, errors='replace', timeout=900)


def put(t, a, b):
    assert t.count(a) == 1, (t.count(a), a)
    return t.replace(a, b)


spec = importlib.util.spec_from_file_location('next6_apply', N + r'\apply.py')
ap = importlib.util.module_from_spec(spec)
spec.loader.exec_module(ap)
if not os.path.exists(A + r'\IOS6LeoCameraTest.h'):
    sys.exit('next5 is not in the tree')
if b'camDead' not in ap.read(ap.CAM):
    ap.main(['out', out])
    was, now = ap.read, ap.texts(False)
    ap.read = lambda p: now[p]
    back = ap.texts(True)
    ap.read = was
    same = all(back[p] == was(p) for p in now)
    bad |= not same
    print('undo gives the same bytes:', 'OK' if same else 'FAILED')
what = sys.argv[1:]
if what != ['phone']:
    with open(C + r'\next4\out\camera_test_full.cpp', encoding='utf-8') as f:
        old = f.read()
    with open(C + r'\next5\test_main.inc', encoding='utf-8') as f:
        five = f.read()
    # the stronger model
    old = put(old, 'static uint32_t pinLevels() {', '''static uint32_t reset210; static bool pclk() { return clockOn[40] && reg[0x100] == 1 && resetHigh() && !bad("Snopclk"); }
static uint32_t pinLevels() {''')
    old = put(old, 'static uint32_t pinLevels() { static uint32_t n; uint32_t noise = ++n * 0x9e3779b9u >> 13; return ',
              'static uint32_t pinLevels() { static uint32_t n; uint32_t noise = ++n * 0x9e3779b9u >> 13; if (bad("Sblind")) return 0; if (bad("Slines")) return pclk() ? noise & 0x6000 : 0; return ')
    old = put(old, 'if (region == 1) return off == 0x290 ?', 'if (region == 1) return off == 0x210 ? reset210 : off == 0x290 ?')
    old = put(old, 'if (region == 0) { i2cWrite(off, v); return; }', 'if (region == 0) { i2cWrite(off, v); return; } if (region == 1) { CHECK(off == 0x210 && !((v ^ reset210) & ~1u) && resetArg == 1); reset210 = v; return; }')
    old = put(old, 'static uint32_t gpio[0x1000 / 4];', 'static int resetArg = -1; static uint32_t gpio[0x1000 / 4];')
    old = put(old, 'case 68: CHECK(clockOn[41]); vfeSource = *a; return 0;', 'case 68: CHECK(clockOn[41]); if (bad("Snosource") && vfeSource == 1 && !*a) return -5; vfeSource = *a; return 0;')
    old = put(old, 'vfeSource >= 0); vfeTick(); }', 'vfeSource >= 0); if (vfeSource == 1 && !pclk() || reset210 & 1) { puts("THE PHONE STANDS STILL"); exit(9); } vfeTick(); }')
    old = put(old, 'static bool PE_parse_boot_argn(const char *n, void *o, int) { CHECK(!strcmp(n, "leo_camera"));',
              'static bool PE_parse_boot_argn(const char *n, void *o, int) { if (!strcmp(n, "leo_camera_reset")) { if (resetArg < 0) return false; *(int *)o = resetArg; return true; } CHECK(!strcmp(n, "leo_camera"));')
    head = old[:old.index('// PC test of cam_session')]
    # a lost pixel clock: the sensor stops by itself while the block counts
    head = put(head, 'static void IOSleep(unsigned ms) {', 'static void IOSleep(unsigned ms) { if (ms == 150 && (bad("Slost") || bad("Snosource"))) reg[0x100] = 0;')
    five = put(five, 'camFound = camStuck = false;', 'camFound = camStuck = camDead = camExternal = false; vfeSource = -1; reset210 = 0;')
    five = put(five, ' if (m == "nohalt") {', ''' if (m == "Sreset" || m == "SresetArg") { reset210 = 0x31; if (m == "SresetArg") resetArg = 1; CHECK(run(2)); CHECK(S.result == (resetArg == 1 ? LEO_CR_PASSED : LEO_CR_FAILED) && reset210 == 0x31);
  if (resetArg != 1) { CHECK(S.why == LEO_CW_NO_CLOCK && ios6leo_camtest_set(1, 3) == -1); puts("OK"); return 0; } CHECK(run(3)); CHECK(S.result == LEO_CR_PASSED && reset210 == 0x31); puts("OK"); return 0; }
 if (m == "Sblind") { mode = m; CHECK(run(3)); CHECK(S.result == LEO_CR_FAILED && S.why == LEO_CW_NO_SENSOR); puts("OK"); return 0; }
 if (m == "Slines") { mode = m; CHECK(run(3)); CHECK(S.result == LEO_CR_PASSED && S.good); puts("OK"); return 0; }
 if (m == "Slost") { mode = m; CHECK(run(3)); CHECK(S.result == LEO_CR_FAILED && !S.restart && !S.good); mode = ""; CHECK(run(3)); CHECK(S.result == LEO_CR_PASSED); puts("OK"); return 0; }
 if (m == "Snosource") { mode = m; CHECK(run(3)); CHECK(S.result == LEO_CR_FAILED && S.why == LEO_CW_RESTART && S.restart); CHECK(ios6leo_camtest_set(1, 1) == -1); puts("OK"); return 0; }
 if (m == "Sfinger") { leoAuxBusOwner->previousDown = true; uint64_t from = T; CHECK(run(3)); CHECK(S.result == LEO_CR_FAILED && (T - from) / 1e9 < 30); leoAuxBusOwner->previousDown = false; CHECK(run(1) && run(2) && run(3)); CHECK(S.result == LEO_CR_PASSED); puts("OK"); return 0; }
 if (m == "nohalt") {''')
    # tried stays over a repeated count
    five = put(five, 'mode = ""; CHECK(run(raw)); CHECK(S.open); puts("OK"); return 0; }', 'mode = ""; CHECK(run(1) && run(2) && run(3)); CHECK(S.tried == S.good); CHECK(run(raw)); CHECK(S.open); puts("OK"); return 0; }')
    for name, text in (('old', old), ('new', head + five)):
        with open(out + '\\' + name + '.cpp', 'w', encoding='utf-8', newline='\n') as f:
            f.write(text)
    inc = ['-iquote', out, '-iquote', A, '-iquote', C + r'\next', '-I' + out, '-I' + A, '-I' + C + r'\next\kernel']
    say('transport', run([GXX.replace('g++', 'gcc'), '-w', '-O1', '-iquote', A, '-c', A + r'\leo_touch_transport.c', '-o', out + r'\t.o']))
    for exe, src, more in (('old', 'old', []), ('keep0', 'new', []), ('keep1', 'new', ['-DLEO_CAMTEST_KEEP=1'])):
        say('compile ' + exe, run([GXX, '-std=c++17', '-O1', '-static', *more, *inc, out + '\\' + src + '.cpp', out + r'\t.o', '-o', out + '\\' + exe + '.exe']))
    for m in ('normal', 'evt4', 'nack', 'finger', 'dead', 'pin', 'vfeclock', 'nohalt', 'nomem', 'short', 'overrun', 'Sclosed', 'Sgone', 'Snoframes', 'Sfault', 'Sstuck', 'Srail', 'Snopclk', 'Sclkbit', 'Sclamp', 'Sison', 'Sfinger'):
        say('camera ' + m, run([out + r'\old.exe', m]))
    for exe in ('keep0', 'keep1'):
        for m in ('normal', 'full', 'nocard', 'badcard', 'nothread', 'dead', 'Sclamp', 'Sison', 'freeze', 'Snopclk', 'Srail', 'nohalt', 'dark', 'nomem', 'short', 'overrun', 'leave',
                  'Sreset', 'SresetArg', 'Sblind', 'Slines', 'Slost', 'Snosource', 'Sfinger'):
            say(exe + ' ' + m, run([out + '\\' + exe + '.exe', m]))
if what != ['pc']:
    E, B = X + r'\BUILD\obj\EXPORT_HDRS', X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO'
    with open(C + r'\next2\check.py', encoding='utf-8') as f:
        defs = re.search(r"DEFS = '([^']+)'", f.read()).group(1).split()
    O = B + r'\iokit\RELEASE'
    cmd = [CLANG, '-target', 'armv7-apple-ios6.0', '-c', '-o', out + r'\touch.o', '-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions', '-w', '-fno-builtin', '-nostdinc', '-O2']
    cmd += ['-D' + d for d in defs] + ['-I' + O, '-include', O + r'\meta_features.h']
    cmd += ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')] + ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + r'\iokit']
    for d in (X + r'\osfmk\libsa', X + r'\osfmk', X + r'\security', X, A):
        cmd += ['-idirafter', d]
    with open(A + r'\IOS7LeoHIDTouch.cpp', 'rb') as f, open(out + r'\IOS7LeoHIDTouch.cpp', 'wb') as g:     # beside the changed headers, so that they win
        g.write(f.read())
    with open(A + r'\IOS6LeoCameraDevice.h', 'rb') as f, open(out + r'\IOS6LeoCameraDevice.h', 'wb') as g:
        g.write(f.read())
    for keep in (0, 1):
        say('phone compile IOS7LeoHIDTouch.cpp keep %d' % keep, run(cmd + ['-DLEO_CAMTEST_KEEP=%d' % keep, '-iquote', out, '-iquote', A, out + r'\IOS7LeoHIDTouch.cpp']))
    with open(out + r'\touch.o', 'rb') as f:
        assert b'held in reset' in f.read(), 'the old header was compiled'
sys.exit('FAILED' if bad else print('ALL PC CHECKS OK'))
