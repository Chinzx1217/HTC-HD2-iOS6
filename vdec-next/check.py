"""check.py   places in the tree, undo round trip, phone compile of the serial driver with the decoder in it. Writes only into vdec-next\\out.
The PC test of the whole chain is separate (minutes): tests\\run_chain.py Test360light.mp4"""
import ctypes
import importlib.util
import os
import re
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
out = H + r'\out'
os.makedirs(out, exist_ok=True)
spec = importlib.util.spec_from_file_location('mine', H + r'\apply.py')
mine = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mine)
show3 = mine.show3

new = mine.build()
back = mine.build(True, new)
assert all(mine.read(f) == t for f, t in back.items())
print('undo round trip: OK')
X, A = show3.X, show3.A
E, R = X + r'\BUILD\obj\EXPORT_HDRS', X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO'
CLANG = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe'
defs = ('KERNEL KERNEL_PRIVATE XNU_KERNEL_PRIVATE PRIVATE DRIVER_PRIVATE __MACHO__=1 APPLE NeXT __APPLE_API_PRIVATE __APPLE_API_UNSTABLE '
        'ARM __arm__ ARCH_PRIVATE IOASSERT=0 BOARD_CONFIG_QSD8250_LEO ARM_BOARD_CONFIG_QSD8250_LEO')
O = R + r'\iokit\RELEASE'
for f in (show3.SER, mine.PE):
    place = out + '\\' + os.path.basename(f)
    with open(place, 'wb') as o:
        o.write(new[f])
    cmd = [CLANG, '-target', 'armv7-apple-ios6.0', '-c', '-o', place + '.o', '-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions']
    cmd += ['-fno-builtin', '-nostdinc', '-O2', '-mfpu=none', '-w', '-Werror=implicit-function-declaration'] + ['-D' + d for d in defs.split()]
    cmd += ['-I' + O, '-include', O + r'\meta_features.h', '-iquote', H + r'\kernel', '-iquote', A]
    cmd += ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')]
    cmd += ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + r'\iokit', '-idirafter', X + r'\osfmk\libsa', '-idirafter', X + r'\osfmk']
    r = subprocess.run(cmd + [place], capture_output=True, text=True, creationflags=0x40 | 0x08000000)
    print('phone compile', os.path.basename(f) + ':', 'FAILED\n' + r.stderr[:5000] if r.returncode else 'OK')
    if r.returncode:
        sys.exit('FAILED')
    r = subprocess.run([os.path.dirname(CLANG) + r'\llvm-nm.exe', place + '.o'], capture_output=True, text=True, creationflags=0x08000000)
    print('  vdec symbols:', ' '.join(re.findall(r'[TU] _ios6leo_register_vdec', r.stdout)), '| helpers:',
          ' '.join(sorted(set(re.findall(r' U _(mem\w+|bzero|__\w*(?:div|mod)\w*|proc_selfname|flush_dcache|str\w+)', r.stdout)))))
    # every name it needs must be in the last built kernel's own symbols, or in one of these two files
    if f == show3.SER:
        need = set(re.findall(r' U (\S+)', r.stdout))
        old = subprocess.run([os.path.dirname(CLANG) + r'\llvm-nm.exe', O + r'\IOS6LeoUSBSerial.o'], capture_output=True, text=True, creationflags=0x08000000)
        if old.stdout:
            print('  new outside names against the last build:', ' '.join(sorted(need - set(re.findall(r' U (\S+)', old.stdout)))) or 'none')
        else:
            print('  (no object of the last build to compare the names with)')
print('CHECK DONE')
