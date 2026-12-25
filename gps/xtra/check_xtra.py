"""check_xtra.py SCRATCH-DIR   apply_xtra.py on a copy and back, also before and after cell\\modem\\apply.py; all cases of check_next.py and the orbit
data cases on the made-up modem; phone compile of IOS6LeoAudio.cpp and kern_exec.c. Reads the tree only. Idle, one compiler at a time."""
import ctypes
import os
import re
import shlex
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
ctypes.windll.kernel32.SetErrorMode(0x8003)
sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
G = os.path.dirname(H)
sys.path[:0] = [H, os.path.join(os.path.dirname(G), 'cell', 'modem')]
import apply as cell  # noqa: E402
import apply_xtra as patch  # noqa: E402

W, A, X, out = patch.W, patch.A.rstrip('\\'), patch.X, os.path.abspath(sys.argv[1])
FLAGS = 0x40 | 0x08000000
new = patch.change({})
assert all(patch.read(p) == t for p, t in patch.change(dict(new), True).items())
if not os.path.exists(cell.NEW[0][0]):                       # not merged yet: both orders
    a = cell.change(dict(new), False)
    b = patch.change(cell.change({}, False))
    norm = {p: sorted(t.splitlines()) for p, t in a.items()}
    assert norm == {p: sorted(t.splitlines()) for p, t in b.items()}
    back = patch.change(cell.change(dict(a), True), True)
    assert all(patch.read(p) == t for p, t in back.items())
print('undo round trip OK, fits with cell\\modem\\apply.py in both orders', flush=True)
os.makedirs(out, exist_ok=True)
for p, t in new.items():
    with open(os.path.join(out, os.path.basename(p)), 'wb') as f:
        f.write(t)

# the model and the cases of check_next.py, as they are there
with open(G + r'\check_next.py', encoding='utf-8') as f:
    s = f.read()
s = s[s.index('def once(t, a, b):'):s.index("GXX = r'")]
space = {'A': A, 'W': W, 'H': G, 'out': out}
exec(compile(s, 'check_next.py', 'exec'), space)
once = space['once']

name = out + r'\modem_test.cpp'
m = open(name, encoding='utf-8').read()
m = once(m, 'static unsigned timeCalls;', 'static unsigned timeCalls, xtraCalls, xtraFull; static std::string xtraGot; static void (*xtraPart)(unsigned);')
m = once(m, 'proc != 0x1e && sw(w[11]) != clientId', 'proc != 0x1e && proc != 0x1a && sw(w[11]) != clientId')
m = once(m, '        reply(sw(w[1]), h[3], proc == 2 ? clientId : 0, 1);\n', '''        if (proc == 0x1a) { // 0, client, 0, length, length, bytes, part, parts, 1
            const uint32_t n = sw(w[14]), r = (n + 3) & ~3U; const uint32_t *e = w + 16 + r / 4; xtraCalls++;
            if (h[5] > 480 || !n || n > 400 || h[5] != 4 + 40 + 32 + r || sw(w[11]) || sw(w[12]) != clientId || sw(w[13]) || sw(w[15]) != n || sw(e[2]) != 1) { puts("FAIL orbit call"); exit(1); }
            if (sw(e[0]) == 1) xtraGot.clear();
            if (xtraGot.size() != (sw(e[0]) - 1) * 400) { puts("FAIL order of the parts"); exit(1); }
            xtraGot.append((const char *)(w + 16), n); if (sw(e[0]) == sw(e[1])) xtraFull++;
            const unsigned part = sw(e[0]); if (xtraPart) xtraPart(part);
            if (mode == "xmute" && part == 7) continue;
            if (mode == "xdeny" && part == 1) { rr(1, 1, h[3], le({0x8001001c, w[1], sw(1), sw(1), 0, 0, 0, 0})); continue; }
            if (mode == "xrefuse" && part == 103) { reply(sw(w[1]), h[3], 0xffffffff, 1); continue; }
        }
        reply(sw(w[1]), h[3], proc == 2 ? clientId : 0, 1);
''')
with open(name, 'w', encoding='utf-8') as f:
    f.write(m)

name = out + r'\gps_test_next.cpp'
g = open(name, encoding='utf-8').read()
g = once(g, 'static uint64_t offAt, closedAt;', '''#define IOMalloc malloc
#define IOFree(p, n) free(p)
static uint64_t offAt, closedAt;''')
g = g.replace('#include "IOS6LeoGPS.h"', '#undef IOMalloc\n#define IOMalloc malloc\n#define IOFree(p, n) free(p)\n#include "IOS6LeoGPS.h"', 1).replace(
    '#define IOMalloc malloc\n#define IOFree(p, n) free(p)\nstatic uint64_t offAt', 'static uint64_t offAt', 1)
g = once(g, 'withGPS = 0;\n    if (mode == "modem1")', 'withGPS = 0;\n    if (mode[0] == \'x\' && mode != "xone") withGPS = 5;\n    if (mode == "modem1")')
g = once(g, 'int main(int c, char **v)\n', '''static std::string orbit(char fill, unsigned size = 41013, unsigned week = 2450)
{
    std::string s(size, fill); s[0] = 1; for (int i = 0; i < 4; i++) { s[11 + i] = (char)(size >> (24 - 8 * i)); s[17 + i] = (char)(443781623U >> (24 - 8 * i)); }
    s[15] = (char)(week >> 8); s[16] = (char)week; for (unsigned i = 30; i < size; i++) s[i] = (char)(fill + i * 7); return s;
}
static int give(const std::string &s) { return ios6leo_xtra_set((const unsigned char *)s.data(), s.size()); }
static struct leo_xtra_state X() { struct leo_xtra_state s; ios6leo_xtra_state(&s); return s; }
static void once_more() { pairs = 0; ios6leo_gps_node_open(true); plan.clear(); in(30, shut); round_(); check(pairs > 5, "no positions"); }
static int orbits()
{
    const std::string a = orbit(3), b = orbit(9, 52345);
    if (mode == "xone") { check(give(a) == -1 && !X().have && !X().wanted, "taken without leo_gps=5"); once_more(); check(!timeCalls && !xtraCalls && !X().wanted, "given"); return bad; }
    check(gpsMode == 1 && gpsClock == 2 && X().have && !X().wanted && X().state == LEO_XTRA_NONE, "start");
    std::string s = a; s[14]++; check(give(s) == -1, "wrong size"); s = a; s[0] = 2; check(give(s) == -1, "wrong mark"); check(give(orbit(3, 41013, 1426)) == -1, "old week");
    check(give(orbit(3, 4095)) == -1 && give(orbit(3, 102001)) == -1 && give(std::string(41013, 0)) == -1 && !xtraData, "wrong files");
    if (mode == "xmid") {
        in(9, [] { check(X().wanted && !xtraCalls, "wanted"); check(!give(orbit(3)), "give"); check(X().state == LEO_XTRA_WAITS, "waits"); }); in(40, shut); round_();
        check(xtraGot == a && xtraFull == 1 && timeCalls == 1 && X().state == LEO_XTRA_TAKEN && pairs > 5 && !gpsNow.error, "in the middle of a search"); check(!X().wanted, "wanted after the end");
        once_more(); check(xtraFull == 1 && timeCalls == 2, "given twice"); check(!give(b), "newer"); once_more(); check(xtraGot == b && xtraFull == 2, "the newer one");
        has(cmd(" log"), "orbits 1, error 0"); has(outText, "taken by the receiver, 52345 bytes, parts 131");
    } else if (mode == "xgive" || mode == "xmax") {
        const std::string big = orbit(5, mode == "xmax" ? 102000 : 41200); check(!give(big), "give"); once_more(); check(xtraGot == big && procs[0] == 2 && procs.back() == 3, "content");
    } else if (mode == "xrefuse" || mode == "xdeny" || mode == "xmute") {
        check(!give(a), "give"); once_more(); const unsigned n = xtraCalls; once_more(); check(xtraCalls == n, "tried again"); check(X().state == LEO_XTRA_REFUSED && !gpsNow.error, "state");
        check(X().error == (mode == "xrefuse" ? -16 : mode == "xdeny" ? -101 : -2), "error number"); has(cmd(" log"), "not taken by the receiver"); has(outText, "time given 1");
    } else if (mode == "xleave") { // Location Services off in the middle of it: the next search gives it from the start
        xtraPart = [](unsigned p) { if (p == 20 && xtraCalls == 20) shut(); }; check(!give(a), "give"); round_(); check(xtraCalls == 20 && X().state == LEO_XTRA_WAITS && !receiver, "does not stop"); once_more();
        check(xtraGot == a && xtraFull == 1 && X().state == LEO_XTRA_TAKEN, "not given later");
    } else if (mode == "xnewer") {
        xtraPart = [](unsigned p) { if (p == 20 && xtraCalls == 20) check(!give(orbit(9, 52345)), "newer"); }; check(!give(a), "give"); once_more(); check(xtraGot == b && xtraFull == 1 && X().state == LEO_XTRA_TAKEN, "newer one");
    } else if (mode == "xrestart") { // the modem's software starts again: it has forgotten the orbits
        check(!give(a), "give"); in(12, [] { ctl({2}); }); in(80, shut); round_(); check(gpsNow.error == -14 && X().state == LEO_XTRA_WAITS && xtraFull == 1, "forgotten"); once_more(); check(xtraFull == 2, "not given again");
    } else if (mode == "xagain") { // it starts again while the parts are on the way
        xtraPart = [](unsigned p) { if (p == 20 && xtraCalls == 20) { ctl({2}); sinceResume = 0; } }; // a modem that starts anew has no old count check(!give(a), "give"); in(80, shut); round_(); check(gpsNow.error == -14 && X().state == LEO_XTRA_WAITS, "restart during the parts"); once_more(); check(xtraGot == a, "after it");
    } else if (mode == "xclock") { wall = 1262304000U; check(!give(a), "give"); once_more(); check(!xtraCalls && !timeCalls && X().state == LEO_XTRA_REFUSED, "without a clock"); }
    has(cmd(" log"), "0102", false); has(outText, "00304", false); return bad;
}
int main(int c, char **v)
''')
g = once(g, '    ios6leo_gps_node_open(true); in(0.5, shut); round_(); check(procs.empty()',
         '    if (mode[0] == \'x\') { ios6leo_gps_node_open(true); orbits(); puts(bad ? "FAILED" : "PASSED"); return bad; }\n    ios6leo_gps_node_open(true); in(0.5, shut); round_(); check(procs.empty()')
with open(name, 'w', encoding='utf-8') as f:
    f.write(g)

GXX = r'E:\Tools\msys64\ucrt64\bin\g++.exe'
env = dict(os.environ, PATH=os.path.dirname(GXX) + os.pathsep + os.environ['SystemRoot'] + r'\system32')
exe, bad = out + r'\gps_test_xtra.exe', 0
subprocess.run([GXX, '-std=c++17', '-static', '-Wall', '-Wno-unused', '-Wno-format-truncation', '-I' + out, '-idirafter', A, name, '-o', exe], env=env, check=True, creationflags=FLAGS)
for mode in ('normal moving off busy hdop void guess late full never nogps restart disabled modem1 silent stall ring time oldclock '
             'xone xmid xgive xmax xrefuse xdeny xmute xleave xnewer xrestart xagain xclock').split():
    r = subprocess.run([exe, mode], env=env, creationflags=FLAGS, capture_output=True, text=True, timeout=300)
    lines = r.stdout.splitlines()
    print(mode, lines[-1] if lines else 'NOTHING %d' % r.returncode, *[x for x in lines if 'FAIL ' in x or (mode == 'xrefuse' and 'orbit data' in x)][:6], sep=' | ', flush=True)
    bad |= r.returncode

E = X + r'\BUILD\obj\EXPORT_HDRS'
CLANG = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe'
defs = ('KERNEL KERNEL_PRIVATE XNU_KERNEL_PRIVATE PRIVATE DRIVER_PRIVATE __MACHO__=1 APPLE NeXT __APPLE_API_PRIVATE __APPLE_API_UNSTABLE ARM '
        '__arm__ ARCH_PRIVATE IOASSERT=0 BOARD_CONFIG_QSD8250_LEO ARM_BOARD_CONFIG_QSD8250_LEO').split()
with open(A + r'\IOS6LeoAudio.cpp', 'rb') as f, open(out + r'\IOS6LeoAudio.cpp', 'wb') as h:
    h.write(f.read())
for name in ('IOS6LeoAudio.cpp', 'kern_exec.c'):
    kind = 'bsd' if name.endswith('.c') else 'iokit'
    O = X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO' + '\\' + kind + r'\RELEASE'
    lang = (['-x', 'c', '-std=gnu99', '-DBSD_KERNEL_PRIVATE', '-DBSD_BUILD', '-Darm', '-D__ARM__', '-Wno-incompatible-library-redeclaration'] if kind == 'bsd' else
            ['-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions', '-Wno-overloaded-virtual', '-Wno-inconsistent-missing-override'])
    cmd = [CLANG, '-target', 'armv7-apple-ios6.0', '-c', '-o', out + '\\' + name + '.o'] + lang
    cmd += ['-fno-builtin', '-nostdinc', '-O2', '-Wall', '-Wno-deprecated-register', '-Wno-undef-prefix', '-Wno-unknown-warning-option', '-Wno-nullability-completeness'] + ['-D' + d for d in defs]
    if kind == 'bsd':
        k = re.search(r'^IDENT=(.*)', open(O + r'\Makefile').read(), re.M)
        cmd += shlex.split(k.group(1).replace('\\"', '"')) if k else []
    cmd += ['-I' + O, '-include', O + r'\meta_features.h'] + (['-I' + X + r'\bsd'] if kind == 'bsd' else [])
    cmd += ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')]
    cmd += ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + r'\iokit']
    for d in (X + r'\osfmk\libsa', X + r'\osfmk', X + r'\libkern', X + r'\bsd', A, X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO\osfmk\RELEASE'):
        cmd += ['-idirafter', d]
    here = X + r'\bsd\kern' if kind == 'bsd' else A
    r = subprocess.run(cmd + ['-iquote', out, '-iquote', here, out + '\\' + name], capture_output=True, text=True, encoding='utf-8', errors='replace', creationflags=FLAGS)
    bad |= r.returncode
    print('\n'.join(x for x in r.stderr.splitlines() if ' error' in x or ('warning' in x and re.search('[Gg]ps|GPS|[Xx]tra', x)))[:3000])
    print(name, 'phone compile:', 'OK' if r.returncode == 0 else 'FAILED', flush=True)
print('FAILED' if bad else 'ALL OK')
sys.exit(bad)
