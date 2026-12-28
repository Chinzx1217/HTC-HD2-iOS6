"""check.py [pc | phone]   PC checks of next11, only into next11\\out: the models of next9 with a picture block that follows the registers, then the phone compile.
The model believes the same register meanings as the patch: it proves the program, not the chip. That is what the comparison on the phone is for."""
import ctypes
import os
import re
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
N = os.path.dirname(os.path.abspath(__file__))
C = os.path.dirname(N)
W = os.path.dirname(C)
X = W + r'\xnu-hd2\xnu'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
O = N + r'\out'
GXX = r'E:\Tools\msys64\ucrt64\bin\g++.exe'
env = dict(os.environ, PATH=os.path.dirname(GXX) + os.pathsep + os.environ['PATH'])
bad = []
PICTURES = 'Pgood P320 Pless Pnested Pswapped Pmixed Pnofinish Pread Pguard Pold Poff Pdark Pwide Pmiddle Pbig Pbigger Pshort Pover'.split()


def get(p):
    with open(p, encoding='utf-8', errors='surrogateescape', newline='') as f:
        return f.read()


def put(p, t):
    with open(p, 'w', encoding='utf-8', errors='surrogateescape', newline='') as f:
        f.write(t)


def run(cmd):
    return subprocess.run(cmd, env=env, capture_output=True, text=True, errors='replace', timeout=600, creationflags=0x40)


def say(name, r, show=False):
    if r.returncode:
        bad.append(name)
    print(name + ':', 'OK' if not r.returncode else 'FAILED %d\n' % r.returncode + (r.stdout + r.stderr)[-400:], flush=True)
    if show and not r.returncode:
        print('   ', '\n    '.join(x for x in r.stdout.splitlines() if x[:1] == 'P'))


def sub(t, a, b, n=1):
    assert t.count(a) == n, (t.count(a), a)
    return t.replace(a, b)


SCENE = r'''
// ---- the scene, in points of the 1296 x 972 picture; colour 0 red 1 green 2 blue, 0..1023 with the black level of 64
static int chipArg = 1, photoArg = 2; static const char *dumpTo;
static int light(double x, double y, int c) {
 if (bad("Pdark")) return 66;
 static const int field[6][3] = {{700, 620, 520}, {560, 180, 160}, {170, 420, 200}, {150, 200, 600}, {620, 560, 150}, {240, 240, 250}};
 const int *f = field[(x < 432 ? 0 : x < 864 ? 1 : 2) + (y < 486 ? 0 : 3)]; return 64 + (int)(f[c] * (0.55 + 0.4 * x / 1296 + 0.05 * y / 972)); }
static int rawPoint(unsigned x, unsigned y, unsigned wide) { const int c = y & 1 ? (x & 1 ? 1 : 2) : (x & 1 ? 0 : 1); return wide > 2000 ? light(x / 2., y / 2., c) : light(x, y, c); }
static void chipPoint(unsigned x, unsigned y, unsigned ow, int *q) {      // brightness, first and second colour byte
 const double by = 1280. / ow, X = 8 + (x + .5) * by, Y = 6 + (y + .5) * by; const int r = light(X, Y, 0) / 4, g = light(X, Y, 1) / 4, b = light(X, Y, 2) / 4;
 const int cb = 128 + (128 * (b - g) - 43 * (r - g)) / (bad("Pnested") ? 512 : 256), cr = 128 + (128 * (r - g) - 21 * (b - g)) / (bad("Pnested") ? 512 : 256);
 q[0] = (77 * r + 150 * g + 29 * b) >> 8; q[1] = bad("Pswapped") ? cb : cr; q[2] = bad("Pswapped") ? cr : cb; }
static bool drawScene() {                                                 // false = no finished picture
 const uint32_t mux = vfe[0x2c / 4], in = vfe[0x11c / 4], wide = in & 0xffff, high = in >> 16; const bool full = reg[0x34c] == 0x0a;
 CHECK(wide == (full ? 2608u : 1296u) && high == (full ? 1960u : 972u));
 const unsigned which = half; half ^= 1; vfe[0xc4 / 4] = half << 5;
 auto place = [&](uint32_t r, uint32_t bytes) { const uint32_t pa = vfe[(r + (which ? 4 : 0)) / 4]; auto i = memoryAt.upper_bound(pa); CHECK(i != memoryAt.begin()); --i; CHECK(pa - i->first + bytes + 4096 <= sizeAt[i->first]); return i->second + (pa - i->first); };
 auto rows = [&](uint32_t r) { const uint32_t n = vfe[(r + 8) / 4] & 0xfff; CHECK((vfe[(r + 12) / 4] >> 4 & 0xfff) == n && vfe[(r + 12) / 4] & 1); return n; };
 auto bytes = [&](uint32_t r) { const uint32_t n = (vfe[(r + 8) / 4] >> 16 & 0x3ff) * 8; CHECK((vfe[(r + 12) / 4] >> 16 & 0xfff) * 8 == n); return n; };
 const uint32_t x0 = vfe[0x120 / 4] >> 16, x1 = (vfe[0x120 / 4] & 0xffff) + 1, y0 = vfe[0x124 / 4] >> 16, y1 = (vfe[0x124 / 4] & 0xffff) + 1; CHECK(x1 <= wide && y1 <= high && !(x0 & 1) && !(y0 & 1));
 if (mux == 0x520) {                                                      // raw, 6 points in 8 bytes
  const uint32_t h = rows(0x40), n = bytes(0x40); CHECK((x1 - x0) * 8 / 6 == n && (x1 - x0) % 6 == 0 && y1 - y0 == h && vfe[0x10 / 4] == 4 && vfe[0x114 / 4] >> 8 == 4);
  uint8_t *to = place(0x40, h * n); const uint32_t last = full && bad("Pshort") ? h - 5 : h;
  for (uint32_t y = 0; y < last; y++) for (uint32_t x = 0; x < n / 8; x++) { uint64_t v = 0; for (int i = 0; i < 6; i++) v |= (uint64_t)rawPoint(x0 + x * 6 + i, y0 + y, wide) << 10 * i; memcpy(to + y * n + x * 8, &v, 8); }
  if (full && bad("Pover")) vfe[8] |= 1u << 20;
  return true; }
 CHECK(mux == 0x30 && vfe[0x10 / 4] == 0x240d4 && vfe[0x114 / 4] >> 8 == 1 && x0 == 0 && y0 == 0 && x1 == 1296 && y1 == 972 && vfe[0x2f4 / 4] == 0x20 && vfe[0x1bc / 4] == 0x9c && vfe[0x1c0 / 4] == 0xca);
 const uint32_t ow = bytes(0x30), oh = rows(0x30); CHECK(bytes(0x40) == ow && rows(0x40) * 2 == oh && ow * 3 == oh * 4 && (ow == 512 || ow == 320));
 CHECK(vfe[0x1e0 / 4] == (1287u | 8u << 16) && vfe[0x1e4 / 4] == (965u | 6u << 16) && vfe[0x2c4 / 4] == ow - 1 && vfe[0x2c8 / 4] == oh - 1);
 CHECK((vfe[0x278 / 4] & 0xfffff) == (1280u << (13 + (vfe[0x278 / 4] >> 20))) / ow && vfe[0x284 / 4] == vfe[0x278 / 4]);
 const uint32_t from = bad("Pless") ? 1 : 0, gw = (vfe[0x274 / 4] >> 16) + from, gh = (vfe[0x280 / 4] >> 16) + from;   // what the scaler really makes
 if (bad("Pnofinish")) return false;
 uint8_t *y8 = place(0x30, ow * oh), *c8 = place(0x40, ow * oh / 2);
 for (uint32_t at = 0; at < ow * oh; at++) { uint32_t y = at / gw, x = at % gw; int q[3]; if (y >= gh || y >= oh || x >= ow) continue; if (bad("Pmixed")) { y8[at] = at * 0x9e3779b9u >> 24; if (at < ow * oh / 2) c8[at] = at * 0x85ebca6bu >> 24; continue; }
  chipPoint(x, y, ow, q); y8[at] = q[0]; if (!(x & 1) && !(y & 1)) { const uint32_t to = y / 2 * gw + x; if (to + 1 < ow * oh / 2) { c8[to] = q[1]; c8[to + 1] = q[2]; } } }
 if (bad("Pguard")) c8[ow * oh / 2 + 64] = 1;
 return true; }
'''


def model():
    t = get(C + r'\next9\out\old.cpp')
    t = sub(t, 'CHECK(addr != 0x3130 && addr != 0x3131);', 'CHECK(addr < 0x3130 || addr > 0x3132); if (addr == 0x34c) CHECK(!running);')
    t = sub(t, 'leo_touch_camera_write(&s, 0x3131, 1) == LEO_TOUCH_ARGUMENT &&', 'leo_touch_camera_write(&s, 0x3131, 1) == LEO_TOUCH_ARGUMENT && leo_touch_camera_write(&s, 0x3132, 1) == LEO_TOUCH_ARGUMENT &&')
    t = sub(t, 'static uint64_t outAt; static bool fingerDown;', 'static uint64_t outAt; static bool fingerDown; static bool running;')
    t = sub(t, 'static bool running, halted, padsReset;', 'static bool halted, padsReset;')
    t = sub(t, 'static std::map<uint32_t, uint8_t *> memoryAt;', 'static std::map<uint32_t, uint8_t *> memoryAt; static std::map<uint32_t, uint32_t> sizeAt;')
    t = sub(t, 'static void drawFrame() {', SCENE + 'static void drawFrame() {')
    t = sub(t, 'if (bad("nomem")) return 0; CHECK(n == 0x68000);', 'if (bad("nomem") || (bad("Pbig") && n > 0x400000) || (bad("Pbigger") && n > 0x68000)) return 0; CHECK(n == 0x68000 || n == 0x67000 || n == 0x19c000 || n == 0x66a000);')
    t = sub(t, 'd->at = memoryPA + buffers++ * 0x100000; memoryAt[d->at] = d->mine;', 'd->at = memoryPA + buffers++ * 0x1000000; memoryAt[d->at] = d->mine; sizeAt[d->at] = n;')
    t = sub(t, 'frameAt += 33000000; if (bad("Sthrough")', 'frameAt += reg[0x387] == 1 ? 65000000 : 33000000; if (bad("Sthrough")')
    t = sub(t, 'if (vfe[0x24 / 4] & 2) { drawFrame();', 'if (mode[0] == \'P\' && vfe[0x24 / 4] & 2) { CHECK(vfe[0x24 / 4] == (vfe[0x2c / 4] == 0x30 ? 3u : 2u)); if (drawScene()) vfe[8] |= 1u << 18; } else if (vfe[0x24 / 4] & 2) { drawFrame();')
    t = sub(t, 'static void sync_() { ', 'static void sync_() { if (bad("Pread")) vfe[0x38 / 4] &= ~0x100u; ')
    t = sub(t, 'CHECK(!strcmp(n, "leo_camera")); if (bootArg < 0)', 'if (!strcmp(n, "leo_camera_chip")) { *(int *)o = chipArg; return true; } if (!strcmp(n, "leo_camera_photo")) { *(int *)o = photoArg; return true; } CHECK(!strcmp(n, "leo_camera")); if (bootArg < 0)')
    t = sub(t, '(camLive[1] ? 1 : 0) &&', '(camLive[1] ? 1 : 0) + (camBig ? 1 : 0) &&')
    t = sub(t, 'tTake, tLight};', 'tTake, tLight, 0};', 2)
    t = sub(t, 'int main(int argc, char **argv) {', get(N + r'\pictures.inc') + 'int main(int argc, char **argv) {')
    t = sub(t, " if (m[0] == 'S') return sessions(m);", " if (m[0] == 'P') { if (argc > 2) dumpTo = argv[2]; return pictures(m); }\n if (m[0] == 'S') return sessions(m);")
    put(O + r'\old.cpp', t)
    put(O + r'\new.cpp', get(C + r'\next9\out\new.cpp'))


def pc():
    model()
    say('transport', run([GXX.replace('g++', 'gcc'), '-w', '-O1', '-iquote', O, '-iquote', A, '-c', O + r'\leo_touch_transport.c', '-o', O + r'\t.o']))
    inc = ['-iquote', O, '-iquote', A, '-iquote', C + r'\next', '-I' + O, '-I' + A, '-I' + C + r'\next\kernel']
    for n in ('old', 'new'):
        say('compile ' + n, run([GXX, '-std=c++17', '-O1', '-static', *inc, O + '\\' + n + '.cpp', O + r'\t.o', '-o', O + '\\' + n + '.exe']))
    if bad:
        return
    for m in PICTURES:
        say('pictures ' + m, run([O + r'\old.exe', m] + ([O + '\\' + m + '.pic'] if m in ('Pgood', 'P320', 'Pless', 'Pnested', 'Pswapped') else [])), True)
    was = get(C + r'\next9\check.py')
    for exe, what in (('old', 'camera'), ('new', 'page')):
        for m in re.findall(r"'(\w+)'", re.search(r"for m in \(([^)]*)\):\s+say\('%s '" % what, was)[1]):
            say(what + ' ' + m, run([O + '\\' + exe + '.exe', m]))
    say('compile chip_test', run([GXX.replace('g++', 'gcc'), '-std=gnu99', '-O2', '-static', '-Wall', '-I' + N + r'\app', '-I' + N + r'\kernel', N + r'\chip_test.c', N + r'\app\picture.c', '-lm', '-o', O + r'\chip_test.exe']))
    for m in ('Pgood', 'P320', 'Pless', 'Pnested', 'Pswapped', ''):
        r = run([O + r'\chip_test.exe'] + ([O + '\\' + m + '.pic'] if m else []))
        say('colours ' + (m or 'photo'), r)
        print('   ', r.stdout.strip().replace('\n', '\n    '))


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
    if bad:
        return
    b = open(O + '\\' + n + '.o', 'rb').read()
    for w in (b'leo_camera_fast', b'leo_camera_chip', b'leo_camera_photo', b'chip pictures: %s', b'2592x1944'):
        if w not in b:
            bad.append('not in the object: %r' % w)


def files():
    sys.path.insert(0, N)
    import apply as ap
    now = ap.texts(False)
    was, ap.read = ap.read, lambda p: now[p]
    back = ap.texts(True)
    ap.read = was
    if any(back[p] != was(p) for p in now):
        bad.append('undo')
    print('undo gives the same bytes:', 'FAILED' if 'undo' in bad else 'OK')
    os.makedirs(O, exist_ok=True)
    for p, t in now.items():
        with open(O + '\\' + os.path.basename(p), 'wb') as f:
            f.write(t)
    code = [re.sub(r'\s+', ' ', x.decode()) for x in (now[ap.ABI], open(N + r'\kernel\hd2cam_abi.h', 'rb').read())]
    if code[0] != code[1]:
        bad.append('the interface file of the library is another one')


files()
if sys.argv[1:] != ['phone']:
    pc()
if sys.argv[1:] != ['pc']:
    phone()
print('FAILED: %s' % bad if bad else 'ALL CHECKS OK')
sys.exit(bool(bad))