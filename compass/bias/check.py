"""check.py SCRATCH-DIR [--pc-only]   the tree with apply_map.py compiled for the phone, the old compass tests on it, and bias_test.cpp.
Also: apply_map.py and hd2-settings\\next\\apply.py in both orders, undone in both orders, and both together compiled for the phone.
Writes only into SCRATCH-DIR; the kernel tree is only read."""
import importlib.util
import os
import re
import shutil
import subprocess
import sys

B = os.path.dirname(os.path.abspath(__file__))
C = os.path.dirname(B)
W = os.path.dirname(C)
X, out = W + r'\xnu-hd2\xnu', os.path.abspath(sys.argv[1])
E, O = X + r'\BUILD\obj\EXPORT_HDRS', X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO\iokit\RELEASE'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
CLANG = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe'
GXX = r'E:\Tools\msys64\ucrt64\bin\g++.exe'
sys.dont_write_bytecode = True
os.makedirs(out, exist_ok=True)
shutil.copyfile(A + r'\IOS6LeoCompass.h', out + r'\IOS6LeoCompass.h')
shutil.copyfile(W + r'\usb-serial\IOS6LeoUSBSerial.cpp', out + r'\IOS6LeoUSBSerial.cpp')
if b'ios6leo_compass_map' not in open(A + r'\IOS6LeoCompass.h', 'rb').read():     # after the merge: test what is in the tree
    subprocess.run([sys.executable, '-B', B + r'\apply_map.py', 'out', out], check=True)
for n in ('IOS7LeoHIDTouch.cpp', 'leo_touch_transport.c', 'IOS6LeoAccel.h'):
    shutil.copyfile(A + '\\' + n, out + '\\' + n)
bad = 0
dirs = [out]


def both():
    """the page's kernel part (hd2-settings) and the live map do not get in each other's way"""
    def load(path, name):
        spec = importlib.util.spec_from_file_location(name, path)
        m = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(m)
        return m
    mine, page = load(B + r'\apply_map.py', 'mine'), load(W + r'\hd2-settings\next\apply.py', 'page')
    files = {p: open(p, 'rb').read() for p in {e[0] for e in mine.EDITS + page.EDITS}}
    if b'ios6leo_compass_map' in files[mine.COM] or b'taken.raw' in files[mine.COM]:
        return print('one of the two is in the tree already: orders not tested')
    results = []
    for first, second in ((mine, page), (page, mine)):
        for back in ((first, second), (second, first)):
            t = dict(files)
            assert mine.change(t, first.EDITS, False) and mine.change(t, second.EDITS, False)
            results.append(dict(t))
            fine = mine.change(t, back[0].EDITS, True) and mine.change(t, back[1].EDITS, True) and t == files
            print('order', first.__name__, second.__name__, '- undone', back[0].__name__, 'first:', 'OK' if fine else 'NOT POSSIBLE')
            assert fine
    assert all(r == results[0] for r in results), 'the order changes the result'
    d = out + r'\both'
    os.makedirs(d, exist_ok=True)
    for p, t in results[0].items():
        open(d + '\\' + os.path.basename(p), 'wb').write(t)
    for p, s in page.NEW:
        shutil.copyfile(s, d + '\\' + os.path.basename(p))
    shutil.copyfile(A + r'\leo_touch_transport.c', d + r'\leo_touch_transport.c')
    dirs.append(d)


both()
defs = 'KERNEL KERNEL_PRIVATE XNU_KERNEL_PRIVATE PRIVATE DRIVER_PRIVATE __MACHO__=1 APPLE NeXT __APPLE_API_PRIVATE __APPLE_API_UNSTABLE ARM __arm__ ARCH_PRIVATE IOASSERT=0 BOARD_CONFIG_QSD8250_LEO ARM_BOARD_CONFIG_QSD8250_LEO'
for where, n in () if '--pc-only' in sys.argv else [(d, n) for d in dirs for n in ('IOS7LeoHIDTouch.cpp', 'IOS6LeoUSBSerial.cpp')]:
    cmd = [CLANG, '-target', 'armv7-apple-ios6.0', '-c', '-o', where + '\\' + n + '.o', '-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions',
           '-Wno-overloaded-virtual', '-Wno-inconsistent-missing-override', '-fno-builtin', '-nostdinc', '-O2', '-Wall', '-Wno-deprecated-register',
           '-Wno-unknown-warning-option', '-Wno-nullability-completeness'] + ['-D' + d for d in defs.split()]
    cmd += ['-I' + O, '-include', O + r'\meta_features.h'] + ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')]
    cmd += ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + r'\iokit']
    for d in (X + r'\osfmk\libsa', X + r'\osfmk', A):
        cmd += ['-idirafter', d]
    r = subprocess.run(cmd + ['-iquote', where, '-iquote', A, where + '\\' + n], capture_output=True, text=True)
    print('\n'.join(x for x in r.stderr.splitlines() if ' error' in x or ('ompass' in x and 'warning' in x))[:3000])
    print(n, '+ kern.leotest' if where != out else '', 'phone compile:', 'OK' if r.returncode == 0 else 'FAILED')
    bad |= r.returncode


def text(path):
    return open(path, encoding='latin1').read()


def put(name, t):
    open(out + '\\' + name, 'w', encoding='latin1').write(t)


mock = text(W + r'\accel\tools\host_test.cpp').split('// ---- microP + BMA150 ----')[0].replace('class IOS6LeoAccelService;', 'class IOS6LeoAccelService; class IOS6LeoCompassService;')
put('mock.h', mock)
put('chip_bus.inc', ''.join(re.findall(r'^int leo_touch_compass_\w+\(.*?^}\n', text(out + r'\leo_touch_transport.c'), re.S | re.M)))
# the real boot argument reader instead of the made-up one
line = [x for x in mock.splitlines() if x.startswith('static bool PE_parse_boot_argn')]
assert len(line) == 1
gen = text(X + r'\pexpert\gen\bootargs.c')
real = '#define CONFIG_EMBEDDED 1\ntypedef int boolean_t;\n#define TRUE 1\n#define FALSE 0\nstatic char bootLine[700];static char *PE_boot_args(void){return bootLine;}\nboolean_t PE_parse_boot_argn(const char *,void *,int);\n' + \
    gen[gen.index('static boolean_t isargsep('):gen.index('extern int IODTGetDefault')] + gen[gen.index('struct i24 {'):gen.index('boolean_t \nPE_imgsrc_mount_supported')]
put('mock_real.h', mock.replace(line[0], real))
model = text(C + r'\compass_test.cpp').split('int main(')[0]
assert 'way * 16 * code(i)' in model and '#include "mock.h"' in model
put('chip_model.inc', model.replace('#include "mock.h"', '#include "mock_real.h"\n#ifndef STEP10\n#define STEP10 166\n#endif\nenum {chipStep=STEP10};').replace('way * 16 * code(i)', 'way * chipStep * code(i) / 10'))

env = dict(os.environ, PATH=os.path.dirname(GXX) + os.pathsep + os.environ['PATH'])


def build(src, exe, first=out, more=()):
    subprocess.run([GXX, '-std=c++17', '-static', '-w', '-iquote', first, '-iquote', out, '-iquote', A, *more, src, '-o', out + '\\' + exe], env=env, check=True)


def go(exe, arg, want=0, quiet=False):
    global bad
    r = subprocess.run([out + '\\' + exe] + ([arg] if arg else []), env=env, capture_output=True, text=True)
    print('---', exe[:-4], arg or 'normal', '' if r.returncode == want else 'FAILED, code %d' % r.returncode)
    if not quiet:
        print(r.stdout, end='')
    bad |= r.returncode != want
    return r.stdout


src = text(C + r'\compass_test.cpp')
if 'leo_accel_pause_ms' in text(out + r'\IOS6LeoCompass.h'):    # the driver pauses now instead of stopping for good; the old last line asks for the stop
    a = 'CHECK(strstr(text, "stopped=1")); n = transfers; run(60000); CHECK(transfers == n);'
    assert src.count(a) == 1
    src = src.replace(a, 'CHECK(strstr(text, "stopped=0") && !strstr(text, "pauses=0"));').replace('chip gone: stops for this boot OK', 'chip gone: pauses OK')
a = 'if (mode == "map") args["leo_cmap"] = 516;'      # it was written when 243 was the default
assert src.count(a) == 1
src = src.replace(a, 'args["leo_cmap"] = mode == "map" ? 516 : 243;')
put('old_test.cpp', src)
build(out + r'\old_test.cpp', 'old_test.exe')
for a in ('', 'command', 'map', 'saturated', 'reversed', 'stuck'):
    go('old_test.exe', a, quiet=True)
for step in (160, 166, 172):
    build(B + r'\bias_test.cpp', 'bias%d.exe' % step, more=['-DSTEP10=%d' % step, '-DLIVE_MAP'])
    for a in ('bootarg', 'magnet', 'live'):
        go('bias%d.exe' % step, a)
for a in ('parse', 'today', 'inflight', 'map', 'bootmap'):
    go('bias166.exe', a)
for m in ('243', '156', '516'):       # 516 is the exact opposite of 243: must come out as 243 with 516 named as the other choice
    log = out + r'\log%s.txt' % m
    open(log, 'w').write(go('bias166.exe', 'log' + m, quiet=True))
    r = subprocess.run([sys.executable, '-B', B + r'\evaluate.py', log], capture_output=True, text=True)
    print(r.stdout[:900] + r.stderr)
    got = re.search(r'boot arguments +leo_cbias=(\S+)', r.stdout)
    v = [int(x) for x in re.split('[,@]', got[1])] if got else None
    true = [118, 9, -22]
    ok = v and all(abs(v[i] - (true[i] + 16.6 * v[3 + i])) < 2.5 for i in range(3)) and (' leo_cmap=%s\n' % ('156' if m == '156' else '243') in r.stdout) and 'measurement: 123' in r.stdout
    flat = re.search(r'flat, raw .*: +(\d+) degrees', r.stdout)         # the flat position had its top edge to the north
    ok = ok and flat and abs((int(flat[1]) - (180 if m == '516' else 0) + 180) % 360 - 180) < 4
    print('evaluate.py on the text of the driver, map %s: %s' % (m, 'OK' if ok else 'FAILED'))
    bad |= not ok
r = subprocess.run([sys.executable, '-B', C + r'\axis_fit.py', '--selftest'], capture_output=True, text=True)
print('axis_fit selftest:', r.stdout.strip() or r.stderr)
bad |= r.returncode
sys.exit('FAILED' if bad else print('ALL TESTS OK'))
