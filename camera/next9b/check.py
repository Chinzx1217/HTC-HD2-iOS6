"""check.py [pc | phone]   PC checks of next9b, only into next9b\\out: the models of next9 with the new rule, then the phone compile of the two sources."""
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
O = C + r'\next9b\out'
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


def pc():
    old = get(C + r'\next9\out\old.cpp')
    new = get(C + r'\next9\out\new.cpp')
    new = sub(new, 'static const unsigned goodEdges = 2;', 'static unsigned goodEdges = 2;')
    new = sub(new, 'S.card == LEO_CARD_GOOD && !S.stopped && !S.open && !S.passed && !S.result); unsigned r', 'S.card == LEO_CARD_GOOD && !S.stopped && S.open && camEdges == 0 && !S.passed && !S.result); unsigned r')
    new = sub(new, 'S.stopped == 3 && !S.passed && !S.open && !S.result);\n  CHECK(run(1)', 'S.stopped == 3 && !S.passed && S.open && !S.result);\n  CHECK(run(1)')
    new = sub(new, 'restart(); look(); CHECK(S.stopped == 3);\n  CHECK(run(1) && run(2) && run(3 + LEO_CK_AGAIN)); CHECK(S.result == LEO_CR_PASSED && !S.stopped && !rec()->stopped);',
              '''restart(); look(); CHECK(S.stopped == 3);
  CHECK(run(1) && run(2) && run(3 + LEO_CK_AGAIN)); CHECK(S.result == LEO_CR_PASSED && !S.stopped && !rec()->stopped);
  // twice, three times running: said, never closed
  CHECK(!ios6leo_camtest_set(1, 1)); for (int i = 0; i < 3; i++) { restart(); look(); CHECK(S.stopped == (i ? LEO_CS_APP : 1) && S.open && camFound && camEdges == 0); CHECK(ct_app_begins()); }
  restart(); look(); CHECK(S.open && S.stopped == LEO_CS_APP); CHECK(run(1) && run(2) && run(3)); mode = "short"; CHECK(run(4 + 16 * goodEdges)); CHECK(S.result == LEO_CR_FAILED && S.open && !S.stopped); restart(); look(); CHECK(S.open && !S.stopped && camEdges == 0);''')
    new = sub(new, 'S.whole == S.good && !S.open && !S.sum);', 'S.whole == S.good && S.open && !S.sum);')
    new = sub(new, 'S.why == LEO_CW_MEMORY && !S.open);', 'S.why == LEO_CW_MEMORY && S.open && camEdges == 0);')
    new = sub(new, 'S.why == LEO_CW_BROKEN_PICTURE && !S.open &&', 'S.why == LEO_CW_BROKEN_PICTURE && S.open &&')
    new = sub(new, 'S.result == LEO_CR_LEFT && !S.open && !S.sum', 'S.result == LEO_CR_LEFT && S.open && !S.sum')
    a, b = new.index(' CHECK(ct_app_begins() && rec()->runs == LEO_CS_APP); restart();'), new.index('#else\n CHECK(!S.open && !S.keeps')
    new = new[:a] + ''' CHECK(ct_app_begins() && rec()->runs == LEO_CS_APP); restart(); look(); CHECK(S.stopped == LEO_CS_APP && S.open && camEdges == (int)goodEdges);   // usable with its polarity, and it says so
 { camLast.magic = CAM_LAST_MAGIC; camLast.pictures = 77; CHECK(ct_write()); memset(&camLast, 0, sizeof camLast); restart(); look(); CHECK(camLast.pictures == 77 && !vfeTouches && clockOn[41] == false && clockOn[40] == false); }
 camLast.pictures = 0; CHECK(ct_app_begins()); ct_app_ended(); restart(); look(); CHECK(S.open && S.stopped == LEO_CS_APP);   // no picture came: still known
 CHECK(ct_app_begins()); camLast.pictures = 5; ct_app_ended(); restart(); look(); CHECK(S.open && !S.stopped);               // a good use
 CHECK(ct_app_begins()); restart(); look(); CHECK(S.open); CHECK(ct_app_begins()); restart(); look(); CHECK(S.open && S.stopped == LEO_CS_APP);         // twice running
 CHECK(run(1) && run(2) && run(3) && run(raw)); CHECK(S.open && !S.stopped); CHECK(ct_app_begins()); ct_app_ended(); restart(); look(); CHECK(S.open && camEdges == (int)goodEdges);
 rec()->keep = 0; rec()->check = ct_sum(rec()); restart(); look(); CHECK(S.open && camEdges == (int)goodEdges);              // of a kernel that kept nothing: counts too
''' + new[b:]
    new = sub(new, 'rec()->stopped = 9; restart(); look(); CHECK(!S.stopped && !S.open &&', 'rec()->stopped = 9; restart(); look(); CHECK(!S.stopped && S.open && camEdges == 0 &&')
    # the app as the very first user of the camera after a start: no id, count or raw before it
    new = sub(new, 'int main(int argc, char **argv) {', '''struct Few { unsigned done; }; static bool sameRead;
static int cold(const std::string &m) {
 goodEdges = 0; pad[0] = 0x00040082; if (m == "coldNocard") cardSectors = 0; if (m == "coldBadcard") cardBad = true; if (m == "coldRubbish") memset(card[8189], 0x5a, 512);
 for (unsigned use = 0; use < 2; use++) {
  look(); CHECK(S.open && camFound && camEdges == 0 && S.card == (m == "coldNocard" ? LEO_CARD_NO : LEO_CARD_GOOD)); CHECK(use || (!writes && !vfeTouches && clockOn.empty() && !camVersion && !camVfe && !camLive[0]));
  Few f = {0}; const LeoCamTaker t = {&f, [](void *w) -> unsigned { return ((Few *)w)->done >= 10 ? CAM_END_CLOSED : CAM_END_NONE; }, [](void *) { return true; },
   [](void *w, const uint8_t *p, bool last, bool torn) { if (last) { CHECK(!torn); ((Few *)w)->done++; } else CHECK(cam_pixel(p, 100, 1) == 600 + 100 / 8); }, [](void *, uint32_t *, uint32_t *, bool) { return false; }};
  CHECK(ct_app_begins()); unsigned why = cam_session(&t); ct_app_ended(); CHECK(why == CAM_END_CLOSED && f.done == 10 && camVersion == 5 && camLast.wholeStarts == 1 && !camLast.blockStarts); quiet(); CHECK(!ctBusy);
  if (!use) { camVfe = camPad = 0; restart(); camVersion = 0; pad[0] = 0x00040082; } }
 puts("OK"); return 0; }
int main(int argc, char **argv) {''')
    new = sub(new, ' // without the boot argument: nothing at all, not even the card\n', ' if (m.compare(0, 4, "cold") == 0) { bootArg = 1; return cold(m); }\n // without the boot argument: nothing at all, not even the card\n').replace('static bool sameRead;', '')
    put(O + r'\old.cpp', old)
    put(O + r'\new.cpp', new)
    say('transport', run([GXX.replace('g++', 'gcc'), '-w', '-O1', '-iquote', A, '-c', A + r'\leo_touch_transport.c', '-o', O + r'\t.o']))
    inc = ['-iquote', O, '-iquote', A, '-iquote', C + r'\next', '-I' + O, '-I' + A, '-I' + C + r'\next\kernel']
    for n in ('old', 'new'):
        say('compile ' + n, run([GXX, '-std=c++17', '-O1', '-static', *inc, O + '\\' + n + '.cpp', O + r'\t.o', '-o', O + '\\' + n + '.exe']))
    for m in ('normal', 'evt4', 'nack', 'finger', 'dead', 'pin', 'vfeclock', 'nohalt', 'nomem', 'short', 'overrun', 'Sclosed', 'Sslow', 'Sgone', 'Snoframes', 'Sgap', 'Sfault', 'Sover', 'Soverall', 'Sguard', 'Saddr', 'Sstuck',
              'Srail', 'Snopclk', 'Sclkbit', 'Sclamp', 'Sison', 'Sfinger', 'set', 'Nopclk', 'Nset', 'Nblind', 'Nmask', 'Nthrough', 'Nless'):
        say('camera ' + m, run([O + r'\old.exe', m]))
    for m in ('normal', 'full', 'nocard', 'badcard', 'nothread', 'dead', 'Sclamp', 'Sison', 'freeze', 'Snopclk', 'Srail', 'nohalt', 'dark', 'nomem', 'short', 'overrun', 'leave', 'Sreset', 'SresetArg',
              'Sblind', 'Slines', 'Slost', 'Snosource', 'Sfinger', 'cold', 'coldNocard', 'coldBadcard', 'coldRubbish'):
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
    for w in (b'the app needs no test', b'the card does not know that it runs'):
        if w not in b:
            bad.append('not in the object: %r' % w)


def undo():
    """The new files into out; undo gives the same bytes; next11 fits behind it."""
    sys.path.insert(0, C + r'\next9b')
    import importlib.util as u
    def load(n):
        m = u.module_from_spec(u.spec_from_file_location(n, C + '\\' + n + r'\apply.py'))
        m.__spec__.loader.exec_module(m)
        return m
    ap, n11 = load('next9b'), load('next11')
    now = ap.texts(False)
    for p, t in now.items():
        with open(O + '\\' + os.path.basename(p), 'wb') as f:
            f.write(t)
    was = ap.read
    ap.read = lambda p: now[p]
    back = ap.texts(True)
    if any(back[p] != was(p) for p in now):
        bad.append('undo')
    print('undo gives the same bytes:', 'FAILED' if 'undo' in bad else 'OK')
    n11.read = lambda p: now[p] if p in now else was(p)
    later = n11.texts(False)
    print('next11 fits behind it: OK', len(later), 'files')


undo()
if sys.argv[1:] != ['phone']:
    pc()
if sys.argv[1:] != ['pc']:
    phone()
print('FAILED: %s' % bad if bad else 'ALL CHECKS OK')
sys.exit(bool(bad))