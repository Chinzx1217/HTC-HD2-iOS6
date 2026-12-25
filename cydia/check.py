"""check.py SCRATCH-DIR [FILE ...]   compiles the changed kernel files as they would be after apply.py, for the phone's processor. Writes only into SCRATCH-DIR."""
import os
import re
import subprocess
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
X, out = W + r'\xnu-hd2\xnu', os.path.abspath(sys.argv[1])
E, B = X + r'\BUILD\obj\EXPORT_HDRS', X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
CLANG = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe'
subprocess.run([sys.executable, '-B', W + r'\cydia\apply.py', 'out', out], check=True)
defs = 'KERNEL KERNEL_PRIVATE XNU_KERNEL_PRIVATE PRIVATE DRIVER_PRIVATE __MACHO__=1 APPLE NeXT __APPLE_API_PRIVATE __APPLE_API_UNSTABLE ARM __arm__ ARCH_PRIVATE IOASSERT=0 BOARD_CONFIG_QSD8250_LEO ARM_BOARD_CONFIG_QSD8250_LEO'
bad = 0
for name, part, src in (('leo_persist.c', 'iokit', A), ('IOS7LeoHFSFile.cpp', 'iokit', A), ('IOS7LeoSDCC2.cpp', 'iokit', A), ('IOS6LeoUSBSerial.cpp', 'iokit', A),
                        ('kern_exec.c', 'bsd', X + r'\bsd\kern'), ('kern_shutdown.c', 'bsd', X + r'\bsd\kern')):
    if sys.argv[2:] and name not in sys.argv[2:]:
        continue
    O = B + '\\' + part + r'\RELEASE'
    lang = ['-x', 'c', '-std=gnu99'] if name.endswith('.c') else ['-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions', '-Wno-overloaded-virtual', '-Wno-inconsistent-missing-override']
    cmd = [CLANG, '-target', 'armv7-apple-ios6.0', '-c', '-o', out + '\\' + name + '.o'] + lang + ['-fno-builtin', '-nostdinc', '-O2', '-Wall',
           '-Wno-deprecated-register', '-Wno-unknown-warning-option', '-Wno-nullability-completeness', '-Wno-undef-prefix'] + ['-D' + d for d in defs.split()]
    if part == 'bsd':
        cmd += ['-DBSD_KERNEL_PRIVATE', '-DCONFIG_MAX_CLUSTERS=8', '-w']
    cmd += ['-I' + O, '-include', O + r'\meta_features.h']
    if part == 'bsd':
        cmd += ['-I' + X + r'\bsd']
    cmd += ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')]
    cmd += ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + r'\iokit', '-I' + X]
    for d in (X + r'\osfmk\libsa', X + r'\osfmk', src):
        cmd += ['-idirafter', d]
    r = subprocess.run(cmd + ['-iquote', out, '-iquote', src, out + '\\' + name], capture_output=True, text=True, creationflags=0x40 | 0x08000000)
    print('\n'.join(x for x in r.stderr.splitlines() if ' error' in x or (re.search('ersist', x) and 'warning' in x))[:4000])
    print(name, 'phone compile:', 'OK' if r.returncode == 0 else 'FAILED', flush=True)
    bad |= r.returncode
sys.exit('FAILED' if bad else print('ALL COMPILED'))
