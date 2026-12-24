"""check.py SCRATCH-DIR   PC tests of the sensor fix, old and new, and the phone compile. Writes only into SCRATCH-DIR.
Run it before the patch is written into the tree."""
import os
import re
import subprocess
import sys

sys.stdout.reconfigure(line_buffering=True)
H = os.path.dirname(os.path.abspath(__file__))
W, out = os.path.dirname(os.path.dirname(H)), os.path.abspath(sys.argv[1])
sys.path.insert(0, H)
import apply  # noqa: E402
from apply import A, ACC, BUS, MAG  # noqa: E402

GXX = r'E:\Tools\msys64\ucrt64\bin\g++.exe'
env = dict(os.environ, PATH=os.path.dirname(GXX) + os.pathsep + os.environ['PATH'])
ACCEL_MAIN = r'''
int main() { IOService platform; char text[512]; setup(); chip.pose[0] = 40;
 args["leo_accel"] = 1; ios6leo_register_accel(&platform); IOS6LeoAccelService *s = accelService; s->opened = true; s->setProperties(interval(33334)); run(2000);
 size_t a = packets.size(); run(60000); unsigned clean = packets.size() - a;
 uint64_t last = T, gap = 0; a = packets.size(); every = 440; for (int i = 0; i < 60000; i++) { size_t n = packets.size(); run(1); if (packets.size() != n) { if (T - last > gap) gap = T - last; last = T; } } every = 0;
 printf("60 s: %u samples on a clean bus, %u with 1 busy answer in 440 transfers, longest gap %u ms\n", clean, (unsigned)(packets.size() - a), (unsigned)(gap / 1000000));
 for (auto &p : packets) CHECK(word(p, 48) == -40 * 256 && word(p, 56) == -65536);
 for (int i = 1; i <= 8; i++) { down = 1; run(100); leoAuxBusOwner->state.ready = 1; a = packets.size(); uint64_t t0 = T; while (packets.size() == a && T - t0 < 60000000000ULL) run(1); s->command(false, text, 512); if (strstr(text, "stopped=1")) { printf("bus fault %d: SENSOR OFF for this boot\n", i); break; } printf("bus fault %d: samples again after %u ms\n", i, (unsigned)((T - t0) / 1000000)); run(10000); }
#ifdef NEW
 failing = 1000000; unsigned n = transfers; run(300000); s->command(false, text, 512); printf("%s300 s without any answer: %u transfers\n", text, transfers - n); CHECK(strstr(text, "stopped=0") && transfers - n < 400 && strlen(text) < 400);
 failing = 0; a = packets.size(); run(32000); CHECK(packets.size() > a + 25); puts("answers again: samples again OK");
 failing = 1000000; run(60000); failing = 0; s->setProperties(interval(0)); run(40000); n = transfers; run(60000); CHECK(transfers == n); puts("nobody asks after a fault: no traffic OK");
#endif
 return 0; }
'''
FAULT = '''static unsigned every, down; static int fault() { if (failing) { --failing; return -4; } if (down) { down = 0; leoAuxBusOwner->state.ready = 0; return -3; } return every && transfers % every == 0 ? -4 : 0; }
static int gate()'''


def one(text, a, b):
    assert text.count(a) == 1, (a, text.count(a))
    return text.replace(a, b)


def test(name, d, src, runs, *flags):
    subprocess.run([GXX, '-std=c++17', '-static', '-w', '-fpermissive', '-iquote', d, '-I' + d, '-iquote', W + A[:-1], *flags, src, '-o', d + r'\t.exe'], env=env, check=True, creationflags=0x40)
    for a in runs:
        r = subprocess.run([d + r'\t.exe'] + ([a] if a else []), env=env, capture_output=True, text=True, creationflags=0x40)
        print('----', name, a, '\n' + r.stdout + r.stderr)
        if r.returncode:
            sys.exit('FAILED')


old = {n: open(W + A + n, 'rb').read() for n in (BUS, ACC, MAG)}
new = apply.build(W)
for x in (r'\new', r'\old', r'\fake' + A):
    os.makedirs(out + x, exist_ok=True)
for n, t in new.items():
    with open(out + r'\fake' + A + n, 'wb') as f:
        f.write(t)
print('undo gives the old files back:', apply.build(out + r'\fake', True) == old)
host = one(open(W + r'\accel\tools\host_test.cpp', encoding='utf8').read(), 'unsigned ready, last_contacts, releases;', 'unsigned ready, last_contacts, releases, last_diagnostic;')
for name, texts in (('old', old), ('new', new)):
    d = out + '\\' + name
    for n, t in texts.items():
        with open(d + '\\' + n, 'wb') as f:
            f.write(t)
    flag = ['-DNEW'] if name == 'new' else []
    test(name + ' bus', d, H + r'\bus_test.cpp', [''], *flag)
    model = one(one(host[:host.index('int main(')], 'static int gate()', FAULT), 'return failing ? (--failing, LEO_TOUCH_BUS_ERROR) : 0;', 'return fault();')
    with open(d + r'\a.cpp', 'w', encoding='utf8') as f:
        f.write(model + ACCEL_MAIN)
    test(name + ' accelerometer', d, d + r'\a.cpp', [''], *flag)
# the existing tests of both sensors; only their last step ("stays off") changes
d = out + r'\new'
with open(d + r'\h.cpp', 'w', encoding='utf8') as f:
    f.write(host[:host.index(' failing = 1000; run(120000);')] + ' puts("ALL OK"); return 0; }\n')
test('accel host_test.cpp', d, d + r'\h.cpp', ['', 'command'])
with open(d + r'\mock.h', 'w') as f:
    f.write(one(host.split('// ---- microP + BMA150 ----')[0], 'class IOS6LeoAccelService;', 'class IOS6LeoAccelService; class IOS6LeoCompassService;'))
with open(d + r'\chip_bus.inc', 'w') as f:
    f.write(''.join(re.findall(r'^int leo_touch_compass_\w+\(.*?^}\n', new[BUS].decode('latin1').replace('\r\n', '\n'), re.S | re.M)))
c = open(W + r'\compass\compass_test.cpp', encoding='utf8').read()
with open(d + r'\c.cpp', 'w', encoding='utf8') as f:
    f.write(c[:c.index(' chip.dead = true; run(120000);')] + r''' chip.dead = true; n = transfers; run(300000); s->command(false, text, 460); CHECK(strstr(text, "stopped=0") && strlen(text) < 440); printf("%schip gone: %u transfers in 300 s, still trying\n", text, transfers - n); CHECK(transfers - n < 3000);
 chip.dead = false; a = packets.size(); run(33000); CHECK(packets.size() > a + 10); puts("chip back: values again\nALL OK"); return 0; }
''')
test('compass_test.cpp', d, d + r'\c.cpp', ['', 'command', 'map', 'saturated', 'reversed', 'stuck'])

X = W + r'\xnu-hd2\xnu'
E, O = X + r'\BUILD\obj\EXPORT_HDRS', X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO\iokit\RELEASE'
with open(d + r'\IOS7LeoHIDTouch.cpp', 'wb') as f:
    f.write(open(W + A + 'IOS7LeoHIDTouch.cpp', 'rb').read())
defs = 'KERNEL KERNEL_PRIVATE XNU_KERNEL_PRIVATE PRIVATE DRIVER_PRIVATE __MACHO__=1 APPLE NeXT __APPLE_API_PRIVATE __APPLE_API_UNSTABLE ARM __arm__ ARCH_PRIVATE IOASSERT=0 BOARD_CONFIG_QSD8250_LEO ARM_BOARD_CONFIG_QSD8250_LEO'
for name in ('IOS7LeoHIDTouch.cpp', BUS):
    lang = ['-x', 'c', '-std=gnu99'] if name.endswith('.c') else ['-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions', '-Wno-inconsistent-missing-override', '-Wno-overloaded-virtual']
    cmd = [r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe', '-target', 'armv7-apple-ios6.0', '-fsyntax-only'] + lang
    cmd += ['-fno-builtin', '-nostdinc', '-Wall', '-Wno-deprecated-register', '-Wno-unknown-warning-option', '-Wno-nullability-completeness'] + ['-D' + x for x in defs.split()]
    cmd += ['-I' + O, '-include', O + r'\meta_features.h'] + ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')]
    cmd += ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + r'\iokit']
    for x in (X + r'\osfmk\libsa', X + r'\osfmk', W + A[:-1]):
        cmd += ['-idirafter', x]
    r = subprocess.run(cmd + ['-iquote', d, '-iquote', W + A[:-1], d + '\\' + name], capture_output=True, text=True, creationflags=0x40)
    print('\n'.join(x for x in r.stderr.splitlines() if ' error' in x or ('warning' in x and re.search('Accel|Compass|transport', x)))[:2000])
    print(name, 'phone compiler accepts it:', r.returncode == 0)
    if r.returncode:
        sys.exit('FAILED')
print('ALL CHECKS OK')
