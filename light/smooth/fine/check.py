"""check.py NEW-SCRATCH-DIR   before apply: undo round trip, fine_test.cpp, phone compile, all with and without light\\smooth's edits. Idle priority."""
import ctypes
import importlib.util
import os
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
out = os.path.abspath(sys.argv[1])
os.makedirs(out)


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


mine, smooth = load('mine', H + r'\apply.py'), load('smooth', os.path.dirname(H) + r'\apply.py')
X = mine.X
starts = {'as it is': {}}
if not os.path.exists(smooth.NEW):
    starts['with smooth'] = {**smooth.build(), smooth.NEW: smooth.data(smooth.NEW_SRC)}

BIN = r'E:\Tools\msys64\ucrt64\bin'
env = dict(os.environ, PATH=BIN + os.pathsep + os.environ['PATH'])
subprocess.run([BIN + r'\g++.exe', '-std=c++17', '-O1', '-Wall', '-Wno-misleading-indentation', '-Wno-unused-function','-static', '-iquote', H, '-iquote', mine.A,
                H + r'\fine_test.cpp', '-o', out + r'\fine.exe'], env=env, check=True)
subprocess.run([out + r'\fine.exe'], env=env, check=True)

E, R = X + r'\BUILD\obj\EXPORT_HDRS', X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO'
CLANG = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe'
DEFS = ('KERNEL KERNEL_PRIVATE XNU_KERNEL_PRIVATE PRIVATE DRIVER_PRIVATE __MACHO__=1 APPLE NeXT __APPLE_API_PRIVATE __APPLE_API_UNSTABLE '
        'ARM __arm__ ARCH_PRIVATE IOASSERT=0 BOARD_CONFIG_QSD8250_LEO ARM_BOARD_CONFIG_QSD8250_LEO')
bad = 0
for n, (name, start) in enumerate(starts.items()):
    new = mine.build(start=start)
    back = mine.build(True, new)
    assert all(t == (start[f] if f in start else mine.data(f)) for f, t in back.items())
    print(name + ': undo round trip OK', flush=True)
    new.update((p, mine.data(s)) for p, s in mine.NEW.items())
    for f, t in new.items():
        here = r'pexpert\arm' if f.startswith(mine.P) else r'iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
        to = '%s\\%d\\%s' % (out, n, here)
        os.makedirs(to, exist_ok=True)
        with open(to + '\\' + os.path.basename(f), 'wb') as o:
            o.write(t)
    for f in (mine.PE, mine.T, mine.SER):
        c = f.endswith('.c')
        here = r'pexpert\arm' if c else r'iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
        O = R + (r'\pexpert\RELEASE' if c else r'\iokit\RELEASE')
        my = '%s\\%d\\%s' % (out, n, here)
        cmd = [CLANG, '-target', 'armv7-apple-ios6.0', '-c', '-o', out + r'\x.o']
        cmd += ['-x', 'c', '-std=gnu99', '-DPEXPERT_KERNEL_PRIVATE'] if c else ['-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions']
        cmd += ['-fno-builtin', '-nostdinc', '-O2', '-mfpu=none', '-w', '-Werror=implicit-function-declaration'] + ['-D' + d for d in DEFS.split()]
        cmd += ['-I' + O, '-include', O + r'\meta_features.h', '-iquote', my, '-iquote', X + '\\' + here]
        cmd += ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')]
        cmd += ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + (r'\pexpert' if c else r'\iokit'), '-idirafter', X + r'\osfmk\libsa', '-idirafter', X + r'\osfmk']
        r = subprocess.run(cmd + [my + '\\' + os.path.basename(f)], capture_output=True, text=True)
        bad |= r.returncode
        print(name, os.path.basename(f), 'phone compile:', 'FAILED\n' + r.stderr[:2500] if r.returncode else 'OK', flush=True)
sys.exit('FAILED' if bad else print('ALL OK'))
