"""check.py [pc | phone]   PC checks of next5\\apply.py, only into next5\\out: the steps, the record on the card and every refusal with the camera models
of next4, for LEO_CAMTEST_KEEP 0 and 1; the camera models of before with the changed IOS6LeoCamera.h; the phone compile of the two changed sources."""
import ctypes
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


def say(name, r, show=''):
    global bad
    bad |= r.returncode != 0
    print(name + ':', 'OK' if not r.returncode else 'FAILED\n' + (r.stdout + r.stderr)[-1500:], show, flush=True)


def run(cmd):
    return subprocess.run(cmd, env=env, capture_output=True, text=True, errors='replace', timeout=900)


if not os.path.exists(A + r'\leo_camtest.h'):
    subprocess.run([sys.executable, '-B', N + r'\apply.py', 'out', out], check=True)
what = sys.argv[1:]
if what != ['phone']:
    with open(C + r'\next4\out\camera_test_full.cpp', encoding='utf-8') as f:
        old = f.read()
    with open(N + r'\test_main.inc', encoding='utf-8') as f:
        mine = f.read()
    cut = old.index('#include "IOS6LeoCamera.h"\n')
    head = old[:old.index('// PC test of cam_session')]
    assert cut < len(head)
    for name, text in (('old', old), ('new', head + mine)):
        with open(out + '\\' + name + '.cpp', 'w', encoding='utf-8', newline='\n') as f:
            f.write(text)
    inc = ['-iquote', out, '-iquote', C + r'\next', '-I' + out, '-I' + A, '-I' + C + r'\next\kernel']
    say('transport', run([GXX.replace('g++', 'gcc'), '-w', '-O1', '-iquote', A, '-c', A + r'\leo_touch_transport.c', '-o', out + r'\t.o']))
    for exe, src, more in (('old', 'old', []), ('keep0', 'new', []), ('keep1', 'new', ['-DLEO_CAMTEST_KEEP=1'])):
        say('compile ' + exe, run([GXX, '-std=c++17', '-O1', '-static', *more, *inc, out + '\\' + src + '.cpp', out + r'\t.o', '-o', out + '\\' + exe + '.exe']))
    for m in ('normal', 'nack', 'finger', 'dead', 'vfeclock', 'nohalt', 'short', 'overrun', 'Sclosed', 'Sgone', 'Snoframes', 'Sfault', 'Sstuck', 'Srail', 'Snopclk', 'Sclkbit', 'Sclamp'):
        say('before, ' + m, run([out + r'\old.exe', m]))
    for exe in ('keep0', 'keep1'):
        for m in ('normal', 'full', 'nocard', 'badcard', 'nothread', 'dead', 'Sclamp', 'Sison', 'freeze', 'Snopclk', 'Srail', 'nohalt', 'dark', 'nomem', 'short', 'overrun', 'leave'):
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
    for keep in (0, 1):
        say('phone compile IOS7LeoHIDTouch.cpp keep %d' % keep, run(cmd + ['-DLEO_CAMTEST_KEEP=%d' % keep, '-iquote', out, '-iquote', A, out + r'\IOS7LeoHIDTouch.cpp']))
    # bsd: the flags of memory\syntax.py, as switches\kernel\apply.py takes them
    with open(W + r'\memory\syntax.py', encoding='utf-8') as f:
        text = f.read().split('\nbad = 0\n')[0]
    s = {'__file__': W + r'\memory\syntax.py', '__name__': 'syntax'}
    exec(compile(text, 'syntax.py', 'exec'), s)
    d, home = out + r'\bsd', X + r'\bsd\kern'
    os.makedirs(d, exist_ok=True)
    with open(out + r'\kern_exec.c', 'rb') as f, open(d + r'\kern_exec.c', 'wb') as g:
        g.write(f.read().replace(b'"../iokit/', b'"%s/iokit/' % X.replace('\\', '/').encode()))
    with open(N + r'\leo_camtest.h', 'rb') as f, open(d + r'\leo_camtest.h', 'wb') as g:
        g.write(f.read())
    r = subprocess.run([s['CLANG'] + 'clang.exe', *s['COMMON'], *s['idents']('bsd'), '-I', d, *s['includes']('bsd'), '-iquote', home, '-include', 'meta_features.h', '-DARCH_PRIVATE',
                        '-DDRIVER_PRIVATE', '-D_KERNEL_BUILD', '-DKERNEL_BUILD', '-DBSD_BUILD', '-DBSD_KERNEL_PRIVATE', '-std=gnu89', '-Wreturn-type', '-Wunused-function', '-Wunused-variable',
                        d + r'\kern_exec.c'], capture_output=True, text=True, errors='replace', cwd=home)
    say('phone compile kern_exec.c', r, '\n'.join(x for x in r.stderr.splitlines() if 'camtest' in x))
    # write and undo on copies: undo has to give back the same bytes
    import importlib.util
    spec = importlib.util.spec_from_file_location('camtest_apply', N + r'\apply.py')
    ap = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(ap)
    was, now = ap.read, ap.texts(False)
    ap.read = lambda p: now[p]
    back = ap.texts(True)
    ap.read = was
    same = all(back[p] == was(p) for p in now)
    bad |= not same
    print('undo gives the same bytes:', 'OK' if same else 'FAILED')
sys.exit('FAILED' if bad else print('ALL PC CHECKS OK'))
