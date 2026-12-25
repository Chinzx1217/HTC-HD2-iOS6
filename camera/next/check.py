"""check.py [SCRATCH-DIR]   second stage of the camera, on this PC only. Writes only into SCRATCH-DIR (default next\\out\\check).
  1. the four changed kernel files as next\\apply.py would make them: phone compile (objects only, no kernel build)
  2. camera_test.cpp with the models enlarged for this stage: the serial commands again, then cam_session (session_test.inc)
  3. picture_test.c
The models follow the Linux source, not a measured chip."""
import ctypes
import os
import re
import shlex
import subprocess
import sys

k = ctypes.windll.kernel32
k.GetCurrentProcess.restype = ctypes.c_void_p
k.SetPriorityClass(ctypes.c_void_p(k.GetCurrentProcess()), 0x40)
sys.stdout.reconfigure(line_buffering=True)
N = os.path.dirname(os.path.abspath(__file__))
C, W = os.path.dirname(N), os.path.dirname(os.path.dirname(N))
X = W + r'\xnu-hd2\xnu'
out = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else N + r'\out\check'
E, O = X + r'\BUILD\obj\EXPORT_HDRS', X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO\%s\RELEASE'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
CLANG = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe'
GXX = r'E:\Tools\msys64\ucrt64\bin\g++.exe'
subprocess.run([sys.executable, '-B', N + r'\apply.py', 'out', out], check=True)
bad = 0
DEFS = 'KERNEL KERNEL_PRIVATE XNU_KERNEL_PRIVATE PRIVATE DRIVER_PRIVATE __MACHO__=1 APPLE NeXT __APPLE_API_PRIVATE __APPLE_API_UNSTABLE ARM __arm__ ARCH_PRIVATE IOASSERT=0 BOARD_CONFIG_QSD8250_LEO ARM_BOARD_CONFIG_QSD8250_LEO'
with open(O % 'bsd' + r'\Makefile', encoding='utf-8') as f:
    IDENT = shlex.split(re.search(r'^IDENT=(.*)$', f.read(), re.M).group(1))   # the switches of the real build
for name in ('IOS7LeoHIDTouch.cpp', 'IOS6LeoUSBSerial.cpp', 'kern_exec.c'):
    c = name.endswith('.c')
    part, home = ('bsd', X + r'\bsd\kern') if c else ('iokit', A)
    lang = ['-x', 'c', '-std=gnu99', '-DBSD_KERNEL_PRIVATE'] + IDENT if c else ['-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions', '-Wno-overloaded-virtual', '-Wno-inconsistent-missing-override']
    cmd = [CLANG, '-target', 'armv7-apple-ios6.0', '-c', '-o', out + '\\' + name + '.o'] + lang + ['-fno-builtin', '-nostdinc', '-O2', '-Wall',
           '-Wno-deprecated-register', '-Wno-unknown-warning-option', '-Wno-nullability-completeness', '-Wno-undef-prefix'] + ['-D' + d for d in DEFS.split()]
    cmd += ['-I' + O % part, '-include', O % part + r'\meta_features.h']
    if c:
        cmd += ['-I' + X + r'\bsd']
    cmd += ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')]
    cmd += ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + r'\iokit']
    for d in (X + r'\osfmk\libsa', X + r'\osfmk', X + r'\security', X, A):
        cmd += ['-idirafter', d]
    r = subprocess.run(cmd + ['-iquote', out, '-iquote', home, out + '\\' + name], capture_output=True, text=True)
    print('\n'.join(x for x in r.stderr.splitlines() if ' error' in x or ('warning' in x and ('LeoCamera' in x or 'leo_camera' in x)))[:3000])
    print(name, 'phone compile:', 'OK' if r.returncode == 0 else 'FAILED')
    bad |= r.returncode != 0

with open(C + r'\camera_test.cpp', encoding='utf-8') as f:
    t = f.read()
for old, new in (
        (' case 58: CHECK(', ' case 52: *a = clockOn[*a] && !bad("Sison"); return 0;\n case 58: CHECK('),
        ('if (region == 2) { if (off == 0x864)', 'if (region == 1) return off == 0 && clockOn[41] && !bad("Sclkbit") ? 4 : 0; if (region == 2) { if (off == 0x850) return pinLevels(); if (off == 0x864)'),
        ('static uint32_t rdReg(void *, uint32_t region', 'static uint32_t pinLevels() { static uint32_t n; uint32_t noise = ++n * 0x9e3779b9u >> 13; return (clockOn[40] ? noise & 0x8000 : 0) | '
         '(reg[0x100] == 1 && resetHigh() && !bad("Snopclk") ? noise & 0x7000 : 0); }\nstatic uint32_t rdReg(void *, uint32_t region'),
        ('bool previousDown; static uint32_t readRegister', 'bool previousDown; static uint64_t nowNanoseconds(void *) { return now(0); } static uint32_t readRegister'),
        ('static uint8_t *memory; static uint32_t memoryPA = 0x20000000;', 'static uint8_t *memory; static uint32_t memoryPA = 0x20000000; static std::map<uint32_t, uint8_t *> memoryAt; static unsigned half;'),
        ('vfe[0x40 / 4] == memoryPA && vfe[0x44 / 4] == memoryPA && rows', 'memoryAt.count(vfe[0x40 / 4]) && memoryAt.count(vfe[0x44 / 4]) && rows'),
        (' for (uint32_t y = 0; y < rows - (bad("short")', ' uint8_t *memory = memoryAt[vfe[(half ? 0x44 : 0x40) / 4]]; half ^= 1; vfe[0xc4 / 4] = half << 5;\n for (uint32_t y = 0; y < rows - (bad("short")'),
        ('if (vfe[1]) { running = false;', 'if (vfe[1]) { running = false; half = 0; vfe[0xc4 / 4] = 0;'),
        ('bad("nohalt") ? 0', 'bad("nohalt") || bad("Sstuck") ? 0'),
        ('struct IOBufferMemoryDescriptor { static', 'struct IOBufferMemoryDescriptor { uint8_t *mine; uint32_t at; static'),
        ('memory = (uint8_t *)calloc(1, n); ++buffers; return new IOBufferMemoryDescriptor; } void *getBytesNoCopy() { return memory; }',
         'IOBufferMemoryDescriptor *d = new IOBufferMemoryDescriptor; d->mine = (uint8_t *)calloc(1, n); d->at = memoryPA + buffers++ * 0x100000; memoryAt[d->at] = d->mine; return d; } void *getBytesNoCopy() { return mine; }'),
        ('*n = 4096; return memoryPA + at; }', '*n = 4096; return this->at + at; }'),
        ('CHECK(!memory[i]); free(memory); memory = 0; --buffers; }', 'CHECK(!mine[i]); memoryAt.erase(at); free(mine); --buffers; }'),
        ('CHECK(!buffers && !leoAuxBusOwner->lock->n); }', 'CHECK(buffers == (camLive[0] ? 1 : 0) + (camLive[1] ? 1 : 0) && !leoAuxBusOwner->lock->n); }\n#include "session_test.inc"'),
        ('pad[0] = 0xffe0ffff;', 'pad[0] = 0xffe0ffff; vfe[0] = 0x20001;'),
        ('\n mode = m;\n', '\n if (m[0] == \'S\') return sessions(m);\n mode = m;\n')):
    if t.count(old) != 1:
        sys.exit('camera_test.cpp: %d times: %r' % (t.count(old), old))
    t = t.replace(old, new)
with open(out + r'\camera_test_next.cpp', 'w', encoding='utf-8', newline='\n') as f:
    f.write(t)
env = dict(os.environ, PATH=os.path.dirname(GXX) + os.pathsep + os.environ['PATH'])
GCC = GXX.replace('g++', 'gcc')
subprocess.run([GCC, '-O1', '-Wall', '-iquote', A, '-c', A + r'\leo_touch_transport.c', '-o', out + r'\transport_pc.o'], env=env, check=True)
subprocess.run([GXX, '-std=c++17', '-O1', '-static', '-iquote', out, '-iquote', N, '-I' + out, '-I' + A, out + r'\camera_test_next.cpp', out + r'\transport_pc.o', '-o', out + r'\camera_test.exe'], env=env, check=True)
for arg in ('normal', 'evt4', 'nack', 'finger', 'dead', 'pin', 'vfeclock', 'nomem', 'nohalt', 'short', 'overrun',
            'Sclosed', 'Sgone', 'Snoframes', 'Sfault', 'Sfinger', 'Sstuck', 'Srail', 'Snopclk', 'Sison', 'Sclkbit'):
    r = subprocess.run([out + r'\camera_test.exe', arg], env=env, capture_output=True, text=True, timeout=60)
    print('---', arg, r.returncode, '\n'.join(r.stdout.splitlines()[-(8 if r.returncode else 2):]))
    bad |= r.returncode != 0
subprocess.run([GCC, '-std=gnu99', '-O2', '-Wall', '-Wextra', '-static', '-I' + N + r'\app', '-I' + N + r'\kernel', N + r'\picture_test.c', N + r'\app\picture.c', '-lm', '-o', out + r'\picture_test.exe'], env=env, check=True)
r = subprocess.run([out + r'\picture_test.exe'], env=env, capture_output=True, text=True, timeout=60)
print(r.stdout)
bad |= r.returncode != 0
sys.exit('FAILED' if bad else print('ALL PC CHECKS OK'))
