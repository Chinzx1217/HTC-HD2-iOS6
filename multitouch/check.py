"""check.py SCRATCH-DIR   phone compile of the changed files as they would be after apply.py, and touch_test.cpp on this PC:
one finger before / after byte for byte (recorded reports), two fingers recorded and made up. Writes only into SCRATCH-DIR."""
import glob
import os
import re
import subprocess
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
X, M, out = W + r'\xnu-hd2\xnu', W + r'\multitouch', os.path.abspath(sys.argv[1])
E, O = X + r'\BUILD\obj\EXPORT_HDRS', X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO\iokit\RELEASE'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
CLANG = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe'
GXX = r'E:\Tools\msys64\ucrt64\bin\g++.exe'
IDLE = 0x40  # IDLE_PRIORITY_CLASS
sys.path.insert(0, M)
import apply  # noqa: E402
sys.stdout.reconfigure(line_buffering=True)

subprocess.run([sys.executable, '-B', M + r'\apply.py', 'out', out], check=True)
new = apply.build(False)
back = dict(new)
for p, at, where, add in reversed(apply.EDITS):
    t = back[p]
    end = b'\r\n' if b'\r\n' in t[:3000] else b'\n'
    a, b = (s.encode().replace(b'\n', end) for s in (at, add))
    back[p] = t.replace(a + b if where == 'after' else b + a, a)
print('undo gives the old files back:', all(back[p] == open(p, 'rb').read() for p in back))

defs = 'KERNEL KERNEL_PRIVATE XNU_KERNEL_PRIVATE PRIVATE DRIVER_PRIVATE __MACHO__=1 APPLE NeXT __APPLE_API_PRIVATE __APPLE_API_UNSTABLE ARM __arm__ ARCH_PRIVATE IOASSERT=0 BOARD_CONFIG_QSD8250_LEO ARM_BOARD_CONFIG_QSD8250_LEO'
bad = 0
for name in ('IOS7LeoHIDTouch.cpp', 'IOS6LeoUSBSerial.cpp'):
    cmd = [CLANG, '-target', 'armv7-apple-ios6.0', '-c', '-o', out + '\\' + name + '.o', '-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions',
           '-Wno-overloaded-virtual', '-Wno-inconsistent-missing-override', '-fno-builtin', '-nostdinc', '-O2', '-Wall', '-Wno-deprecated-register',
           '-Wno-unknown-warning-option', '-Wno-nullability-completeness'] + ['-D' + d for d in defs.split()]
    cmd += ['-I' + O, '-include', O + r'\meta_features.h']
    cmd += ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')]
    cmd += ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + r'\iokit']
    for d in (X + r'\osfmk\libsa', X + r'\osfmk', A):
        cmd += ['-idirafter', d]
    r = subprocess.run(cmd + ['-iquote', out, '-iquote', A, out + '\\' + name], capture_output=True, text=True, creationflags=IDLE)
    print('\n'.join(x for x in r.stderr.splitlines() if ' error' in x or 'warning' in x and re.search('multi|Touch|Times|watch', x))[:3000])
    print(name, 'phone compile:', 'OK' if r.returncode == 0 else 'FAILED')
    bad |= r.returncode

env = dict(os.environ, PATH=os.path.dirname(GXX) + os.pathsep + os.environ['PATH'])
hid = apply.HID


def cut(text, a, b):
    return text[text.index(a):text.index(b, text.index(a))]


for name, text in (('old', open(hid, 'rb').read()), ('new', new[hid])):
    text = text.decode('latin1').replace('\r\n', '\n')
    d = out + '\\' + name
    os.makedirs(d, exist_ok=True)
    with open(d + r'\cut.inc', 'w', encoding='latin1') as f:
        f.write(cut(text, 'static int leoTouchFast=-1;', 'class IOS7LeoHIDQueue') + cut(text, 'void IOHIDEventService::tick(', '/* The green call key')
                + cut(text, 'void IOHIDEventService::poll(void)', 'bool IOHIDEventService::claim('))
    # the kernel has the real include order; C++ here takes the C transport too
    r = subprocess.run([GXX, '-std=gnu++17', '-static', '-O1', '-w', '-fpermissive', '-I' + d] + (['-DPATCHED', '-I' + M + r'\src'] if name == 'new' else [])
                       + ['-I' + A, M + r'\touch_test.cpp', '-o', d + r'\t.exe'], env=env, creationflags=IDLE)
    if r.returncode:
        sys.exit('PC compile FAILED')


def run(name, *a):
    r = subprocess.run([out + '\\' + name + r'\t.exe', *a], env=env, capture_output=True, text=True, creationflags=IDLE)
    if r.returncode:
        print(r.stdout[-600:], r.stderr[-300:])
        sys.exit('FAILED ' + name + ' ' + ' '.join(a))
    return r.stdout


# recorded reports: the log has no times, so 12 ms between touched reports; a lift is put after a file that ends touched
files, seen = [], set()
for p in sorted(glob.glob(W + r'\out\phone-*.txt') + glob.glob(W + r'\phone-logs\bootlog-run55-phone.txt')):
    raw = re.findall(r'TOUCH real-report seq=\d+ .*? raw=([0-9a-f]{18})', open(p, encoding='latin1').read())
    if raw and tuple(raw) not in seen and any(r[-1] != '1' and r[-1] != '0' for r in raw):
        seen.add(tuple(raw))
        t, lines = 100.0, []
        for r in raw + ['5a0000000000000001']:
            lines.append('T %.1f %s' % (t, r))
            t += 12
        f = out + '\\rec%d.txt' % len(files)
        open(f, 'w').write('\n'.join(lines) + '\n')
        files.append((f, os.path.basename(p), sum(int(r[-2:], 16) >> 1 & 3 == 2 for r in raw)))
same = 0
for f, name, two in files:
    for args in ([], ['leo_touch_tap=1'], ['leo_touch_fast=1'], ['leo_touch_fast=1', 'leo_touch_tap=1']):
        old = run('old', 'stream', f, *args)
        assert old.count('\n') > 5
        if run('new', 'stream', f, *args) != old:
            sys.exit('DIFFERENT with the new code switched off: ' + name + str(args))
        if not two:
            for v in ('1', '3', '5'):
                if run('new', 'stream', f, 'leo_touch_multi=' + v, *args) != old:
                    sys.exit('ONE FINGER DIFFERENT with leo_touch_multi=' + v + ': ' + name + str(args))
        same += 1
print('%d recorded one-finger files x 4 settings: old = new switched off = new switched on, every byte and every timer OK (%d runs)' % (sum(not x[2] for x in files), same))
for f, name, two in files:
    if two:
        print('recorded two-finger reports from', name)
        import struct
        for line in run('new', 'stream', f, 'leo_touch_multi=1', 'leo_touch_fast=1', 'leo_touch_tap=1').splitlines():
            w = line.split()
            if len(w) == 3 and w[1] == '328':
                b = bytes.fromhex(w[2])
                g = [struct.unpack_from('<20xb11xii4xI8xI', b, 16 + 104 * k) for k in (1, 2)]
                print('   ', '  '.join('finger %d x=%d y=%d change=%02x' % (q[3], round(q[1] * 479 / 65536), round(q[2] * 799 / 65536), q[4]) for q in g))
sys.stdout.flush()
print(run('new', 'all'))
sys.exit('FAILED' if bad else print('ALL CHECKS OK'))
