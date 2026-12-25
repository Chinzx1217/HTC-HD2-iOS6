"""check.py [tools]   (tools: without the phone compile)   PC checks of "camera full" (next2\\apply.py), only into next2\\out. Phone compile of the two files (objects only), the models of
camera_test.cpp with the real kernel text, then the PC tools on what that text printed: clean, with foreign console text and lost letters, and cut."""
import ctypes
import os
import random
import re
import subprocess
import sys

k = ctypes.windll.kernel32
k.GetCurrentProcess.restype = ctypes.c_void_p
k.SetPriorityClass(ctypes.c_void_p(k.GetCurrentProcess()), 0x40)
sys.stdout.reconfigure(line_buffering=True)
N = os.path.dirname(os.path.abspath(__file__))
C, W = os.path.dirname(N), os.path.dirname(os.path.dirname(N))
X, out = W + r'\xnu-hd2\xnu', N + r'\out'
E, O = X + r'\BUILD\obj\EXPORT_HDRS', X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO\iokit\RELEASE'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
CLANG = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe'
GXX = r'E:\Tools\msys64\ucrt64\bin\g++.exe'
bad = 0


def say(name, ok):
    global bad
    bad |= not ok
    print(name + ':', 'OK' if ok else 'FAILED')


subprocess.run([sys.executable, '-B', N + r'\apply.py', 'out', out], check=True)
with open(A + r'\IOS7LeoHIDTouch.cpp', 'rb') as f, open(out + r'\IOS7LeoHIDTouch.cpp', 'wb') as g:
    g.write(f.read())
DEFS = 'KERNEL KERNEL_PRIVATE XNU_KERNEL_PRIVATE PRIVATE DRIVER_PRIVATE __MACHO__=1 APPLE NeXT __APPLE_API_PRIVATE __APPLE_API_UNSTABLE ARM __arm__ ARCH_PRIVATE IOASSERT=0 BOARD_CONFIG_QSD8250_LEO ARM_BOARD_CONFIG_QSD8250_LEO'
for name in () if 'tools' in sys.argv else ('IOS7LeoHIDTouch.cpp', 'IOS6LeoUSBSerial.cpp'):
    cmd = [CLANG, '-target', 'armv7-apple-ios6.0', '-c', '-o', out + '\\' + name + '.o', '-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions', '-Wno-overloaded-virtual',
           '-Wno-inconsistent-missing-override', '-fno-builtin', '-nostdinc', '-O2', '-Wall', '-Wno-deprecated-register', '-Wno-unknown-warning-option', '-Wno-nullability-completeness',
           '-Wno-undef-prefix'] + ['-D' + d for d in DEFS.split()] + ['-I' + O, '-include', O + r'\meta_features.h']
    cmd += ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')]
    cmd += ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + r'\iokit']
    for d in (X + r'\osfmk\libsa', X + r'\osfmk', X + r'\security', X, A):
        cmd += ['-idirafter', d]
    r = subprocess.run(cmd + ['-iquote', out, '-iquote', A, out + '\\' + name], capture_output=True, text=True)
    print('\n'.join(x for x in r.stderr.splitlines() if ' error' in x or ('warning' in x and 'LeoCamera' in x))[:3000])
    say(name + ' phone compile', r.returncode == 0)

with open(C + r'\next\out\check\camera_test_next.cpp', encoding='utf-8') as f:
    t = f.read()
for old, new in (('#define OSMemoryBarrier() ((void)0)', '#define OSMemoryBarrier() ((void)0)\n#define bcopy(a, b, n) memcpy(b, a, n)'),
                 ('if (stage != 4 && r != -4) printf(', 'if (stage != 4 && stage != 6 && r != -4) printf('),
                 (' CHECK(heap == 162 * 120); CHECK(go(4) == 0 && !heap);',
                  ' CHECK(heap == 162 * 120 + 864 * 480); { std::string one; CHECK(go(6) == 0); one = text; uint64_t from = T; CHECK(go(6) == 0 && one == text); CHECK(text.size() / ((T - from) / 1e9) < 160000);'
                  ' if (argc > 3) { FILE *f = fopen(argv[3], "wb"); fputs(text.c_str(), f); fclose(f); } }\n CHECK(go(4) == 0 && !heap);'),
                 (' CHECK(go(4) == 0 && text == "no picture kept\\n");', ' CHECK(go(4) == 0 && text == "no picture kept\\n"); CHECK(go(6) == 0 && text == "no picture kept\\n");')):
    if t.count(old) != 1:
        sys.exit('camera_test_next.cpp: %d times: %r' % (t.count(old), old))
    t = t.replace(old, new)
with open(out + r'\camera_test_full.cpp', 'w', encoding='utf-8', newline='\n') as f:
    f.write(t)
env = dict(os.environ, PATH=os.path.dirname(GXX) + os.pathsep + os.environ['PATH'])
subprocess.run([GXX.replace('g++', 'gcc'), '-w', '-O1', '-iquote', A, '-c', A + r'\leo_touch_transport.c', '-o', out + r'\transport_pc.o'], env=env, check=True)
subprocess.run([GXX, '-std=c++17', '-O1', '-static', '-iquote', out, '-iquote', C + r'\next', '-I' + out, '-I' + A, '-I' + C + r'\next\kernel', out + r'\camera_test_full.cpp', out + r'\transport_pc.o',
                '-o', out + r'\camera_test.exe'], env=env, check=True)
thumb, full = out + r'\thumb.txt', out + r'\full.txt'
for arg in ('normal', 'evt4', 'nack', 'finger', 'dead', 'pin', 'vfeclock', 'nomem', 'nohalt', 'short', 'overrun',
            'Sclosed', 'Sgone', 'Snoframes', 'Sfault', 'Sfinger', 'Sstuck', 'Srail', 'Snopclk', 'Sison', 'Sclkbit'):
    r = subprocess.run([out + r'\camera_test.exe', arg] + ([thumb, full] if arg == 'normal' else []), env=env, capture_output=True, text=True, timeout=120)
    if r.returncode:
        print(r.stdout[-600:])
    say('model ' + arg, r.returncode == 0)


def tool(name, text):
    p = out + r'\log.txt'
    with open(p, 'w', newline='') as f:
        f.write(text)
    r = subprocess.run([sys.executable, '-B', C + '\\tools\\' + name, p], capture_output=True, text=True)
    print('   ', (r.stdout + r.stderr).strip().replace('\n', '\n    ')[-700:])
    return r.returncode


def spoil(text, every, seed):
    """what a console really does: other text in the middle of a line, a lost letter"""
    rnd, res = random.Random(seed), []
    for line in text.split('\n'):
        if rnd.randrange(every) == 0 and len(line) > 60:
            at = rnd.randrange(8, len(line) - 1)
            line = line[:at] + ('\nIOS6LEO BATTERY 88 percent\n' if rnd.random() < .5 else '') + line[at + 1:]
        res.append(line)
    return '\r\n'.join(res)


with open(full) as f:
    f1 = f.read()
with open(thumb) as f:
    t1 = f.read()


def scene():
    """a made-up photo as the sensor would send it (PIC_ORDER 0, noise), in the lines of the kernel. Upright: red at the top left, blue at the top
    right, green below, a white F that reads right"""
    import base64
    import numpy as np
    sys.path.insert(0, C + r'\tools')
    import full2png as t
    up = np.zeros((648, 480, 3))
    up[:324, :240], up[:324, 240:], up[324:] = (700, 90, 90), (90, 120, 700), (100, 520, 140)
    up *= np.linspace(.6, 1.1, 648)[:, None, None]
    for y, x, h, w in ((380, 160, 220, 36), (380, 160, 36, 150), (470, 160, 36, 110)):
        up[y:y + h, x:x + w] = 900
    c = np.rot90(up, 1)
    yy, xx = np.mgrid[:480, :648]
    red, blue = (yy % 2 == 0) & (xx % 2 == 1), (yy % 2 == 1) & (xx % 2 == 0)
    p = np.where(red, c[:, :, 0], np.where(blue, c[:, :, 2], c[:, :, 1])) + 30 + np.random.default_rng(1).normal(0, 6, (480, 648))
    p = np.clip(p, 0, 1023).astype(np.uint64).reshape(480, -1, 6)
    raw = sum(p[:, :, i] << np.uint64(10 * i) for i in range(6)).astype('<u8').tobytes()
    total = 2166136261
    for x in raw:
        total = (total ^ x) * 16777619 & 0xffffffff
    rows = ['CAMERA-FULL 648 480 864 72 %08x' % total]
    rows += ['F%04x %s %02x%02x' % ((n, base64.b64encode(raw[n * 72:n * 72 + 72]).decode()) + t.check(n, raw[n * 72:n * 72 + 72])) for n in range(5760)]
    return '\n'.join(rows + ['CAMERA-FULL-END', ''])


s1 = scene()
say('full: clean', tool('full2png.py', 'hd2> ' + f1) == 0)
say('full: spoilt once, must say so', tool('full2png.py', spoil(s1, 200, 1)) == 2)
say('full: spoilt twice, put together', tool('full2png.py', spoil(s1, 200, 1) + spoil(s1, 200, 2) + spoil(s1, 200, 5)) == 0)
say('full: cut in the first tenth is refused', tool('full2png.py', s1[:len(s1) // 10]) not in (0, 2))
say('scene: clean', tool('full2png.py', s1) == 0)
say('thumb: clean', tool('dump2png.py', t1) == 0)
say('thumb: spoilt, repaired', tool('dump2png.py', spoil(t1, 60, 3)) == 0)
say('thumb: cut is refused', tool('dump2png.py', t1[:len(t1) // 2]) != 0)
sys.exit('FAILED' if bad else print('ALL PC CHECKS OK'))
