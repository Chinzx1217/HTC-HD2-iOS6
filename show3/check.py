"""check.py   phone compile of the changed kernel files as they would be after apply.py, and the undo round trip.
Reads the tree, writes only into show3\\out; idle, one compiler at a time."""
import ctypes
import os
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, H)
import apply  # noqa: E402

out, X = H + r'\out', apply.X
E, R = X + r'\BUILD\obj\EXPORT_HDRS', X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO'
CLANG = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe'
new = apply.build()
back = apply.build(True, new)
assert all(open(f, 'rb').read() == t for f, t in back.items())
print('undo round trip: OK')
for f, name in apply.NEW.items():
    new[f] = open(os.path.join(H, name), 'rb').read()
part = r'iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
place = {f: os.path.join(out, 'tree', part, os.path.basename(f)) if f == apply.SER else f.replace(X, out + r'\tree') for f in new}
for f, t in new.items():
    os.makedirs(os.path.dirname(place[f]), exist_ok=True)
    with open(place[f], 'wb') as o:
        o.write(t)
defs = ('KERNEL KERNEL_PRIVATE XNU_KERNEL_PRIVATE PRIVATE DRIVER_PRIVATE __MACHO__=1 APPLE NeXT __APPLE_API_PRIVATE __APPLE_API_UNSTABLE '
        'ARM __arm__ ARCH_PRIVATE IOASSERT=0 BOARD_CONFIG_QSD8250_LEO ARM_BOARD_CONFIG_QSD8250_LEO')
bad = 0
for f in (apply.PE, apply.PPP, apply.SHOW, apply.LIGHT, apply.SER):
    c = f.endswith('.c')
    O = R + (r'\pexpert\RELEASE' if c else r'\iokit\RELEASE')
    here = X + r'\pexpert\arm' if c else apply.A
    lang = ['-x', 'c', '-std=gnu99', '-DPEXPERT_KERNEL_PRIVATE'] if c else [
        '-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions', '-Wno-overloaded-virtual', '-Wno-inconsistent-missing-override', '-Wno-deprecated-register']
    cmd = [CLANG, '-target', 'armv7-apple-ios6.0', '-c', '-o', out + '\\' + os.path.basename(f) + '.o'] + lang
    cmd += ['-fno-builtin', '-nostdinc', '-O2', '-mfpu=none', '-Wall', '-Wno-unknown-warning-option', '-Wno-nullability-completeness',
            '-Wno-parentheses', '-Wno-incompatible-library-redeclaration', '-Wno-undef-prefix']
    cmd += ['-D' + d for d in defs.split()] + ['-I' + O, '-include', O + r'\meta_features.h', '-iquote', here]
    cmd += ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')]
    cmd += ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + (r'\pexpert' if c else r'\iokit')]
    for d in (X + r'\osfmk\libsa', X + r'\osfmk'):
        cmd += ['-idirafter', d]
    r = subprocess.run(cmd + [place[f]], capture_output=True, text=True, creationflags=0x40 | 0x08000000)
    bad |= r.returncode
    print(os.path.basename(f), 'phone compile:', 'OK' if not r.returncode else 'FAILED',
          '\n'.join(x for x in r.stderr.splitlines() if ' error' in x or 'warning' in x)[:3000])
sys.exit('FAILED' if bad else print('ALL OK'))
