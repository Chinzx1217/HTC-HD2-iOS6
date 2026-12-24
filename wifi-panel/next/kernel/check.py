"""check.py   apply.py on copies of the tree's files, alone and with wifi-drop\\fix\\apply.py: undo round trip, forget_test.cpp on this PC,
syntax check of the driver and of the two files that include leo_wifi_runtime.h with the phone's compiler flags.
Writes only into wifi-panel\\next\\out\\kcheck; idle; one compiler at a time."""
import ctypes
import importlib.util
import os
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import apply  # noqa: E402

W, A = apply.W, apply.A
OUT, X = os.path.dirname(HERE) + r'\out\kcheck', W + r'\xnu-hd2\xnu'
os.makedirs(OUT, exist_ok=True)
CLANG = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe'
GXX = r'E:\Tools\msys64\ucrt64\bin\g++.exe'
ENV = dict(os.environ, PATH=os.path.dirname(GXX) + os.pathsep + os.environ['PATH'])
spec = importlib.util.spec_from_file_location('fix_apply', W + r'\wifi-drop\fix\apply.py')
fix = importlib.util.module_from_spec(spec)
spec.loader.exec_module(fix)


def tree():
    return {p: open(p, 'rb').read() for p in {apply.RT, apply.WIFI, fix.H, fix.C}}


def fixed(texts):
    for path, old, new in fix.EDITS:
        t = texts[path]
        eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', eol) for x in (old, new))
        assert t.count(a) == 1, ('wifi-drop fix', old[:60])
        texts[path] = t.replace(a, b)
    return texts


now = tree()
mine_in, fix_in = b'PENDING_FORGET' in now[apply.RT], b'leo_wifi_false_downs' in now[apply.WIFI]
print('in the tree: fix', fix_in, '| forget', mine_in)
base = apply.build(True, dict(now)) if mine_in else now
variants = {'tree': dict(base)}
if not fix_in:
    variants['tree+fix'] = fixed(dict(base))
failed = 0
defs = ('KERNEL KERNEL_PRIVATE XNU_KERNEL_PRIVATE PRIVATE DRIVER_PRIVATE __MACHO__=1 APPLE NeXT __APPLE_API_PRIVATE __APPLE_API_UNSTABLE ARM __arm__ '
        'ARCH_PRIVATE IOASSERT=0 BOARD_CONFIG_QSD8250_LEO ARM_BOARD_CONFIG_QSD8250_LEO').split()
E, O = X + r'\BUILD\obj\EXPORT_HDRS', X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO\iokit\RELEASE'
for name, before in variants.items():
    after = apply.build(False, dict(before))
    assert apply.build(True, dict(after)) == before
    d = OUT + '\\' + name
    os.makedirs(d, exist_ok=True)
    for p, t in after.items():
        with open(d + '\\' + os.path.basename(p), 'wb') as f:
            f.write(t)
    text = after[apply.WIFI].decode().replace('\r\n', '\n')

    def cut(start, end):
        assert text.count(start) == 1, start
        i = text.index(start)
        return text[i:text.index(end, i)]
    with open(d + r'\global.inc', 'w', newline='\n') as f:
        f.write(cut('static int runtimeQueue(', 'extern "C" int leo_wifi_runtime_get_status(')
                + cut('extern "C" int leo_wifi_runtime_join(', '/* RFC 2898'))
    with open(d + r'\member.inc', 'w', newline='\n') as f:
        f.write(cut(' uint32_t takeRequests(){', ' void scanFinish(') + cut(' void forgetStep(){', ' /* One powered radio session'))
    gcc = [GXX[:-7] + 'gcc.exe', '-c', '-O1', '-I' + A, A + 'leo_wifi_config.c', '-o', d + r'\config.o']
    subprocess.run(gcc, env=ENV, check=True)
    # leo_wifi_config_load is not used here: a stand-in for its FAT reader
    with open(d + r'\none.c', 'w') as f:
        f.write('int fl32_read_root_file(void){return -1;}\n')
    subprocess.run([GXX[:-7] + 'gcc.exe', '-c', d + r'\none.c', '-o', d + r'\none.o'], env=ENV, check=True)
    subprocess.run([GXX, '-std=gnu++11', '-O1', '-Wall', '-static', '-I' + d, '-I' + A, HERE + r'\forget_test.cpp', d + r'\config.o',
                    d + r'\none.o', '-o', d + r'\forget_test.exe'], env=ENV, check=True)
    r = subprocess.run([d + r'\forget_test.exe'], capture_output=True, text=True)
    print(name + ':', r.stdout.strip(), r.returncode)
    failed |= r.returncode
    cmd = [CLANG, '-target', 'armv7-apple-ios6.0', '-fsyntax-only', '-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions', '-Wno-overloaded-virtual',
           '-Wno-inconsistent-missing-override', '-fno-builtin', '-nostdinc', '-O2', '-Wall', '-Wno-deprecated-register', '-Wno-undef-prefix',
           '-Wno-unknown-warning-option', '-Wno-nullability-completeness'] + ['-D' + x for x in defs]
    cmd += ['-I' + O, '-include', O + r'\meta_features.h'] + ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')]
    cmd += ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + r'\iokit']
    for i in (X + r'\osfmk\libsa', X + r'\osfmk', X + r'\bsd', A):
        cmd += ['-idirafter', i]
    r = subprocess.run(cmd + ['-iquote', d, '-iquote', X + r'\iokit', '-iquote', A, d + r'\IOS6LeoWiFiController.cpp'], capture_output=True, text=True)
    print('\n'.join(x for x in r.stderr.splitlines() if ' error' in x or 'warning' in x)[:3000])
    print(name + ': phone syntax', 'OK' if not r.returncode else 'FAILED')
    failed |= r.returncode
sys.exit('FAILED' if failed else print('ALL OK'))
