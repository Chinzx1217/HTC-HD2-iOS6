"""check.py SCRATCH-DIR   hold_test.c with fix_test.inc as its last part, and the tree's own association cases on this PC with the files as they would be after
apply.py, the undo round trip, and a syntax check of the two phone files (nothing is built). Writes only into SCRATCH-DIR,
idle priority, one compiler at a time. Works before and after `apply.py write`."""
import ctypes
import os
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.windll.kernel32.GetCurrentProcess(), 0x40)
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import apply  # noqa: E402

out, W, A = os.path.abspath(sys.argv[1]), apply.W, apply.A
X, T = W + r'\xnu-hd2\xnu', W + r'\xnu-hd2\tools\wifi-tests'
CLANG = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe'
GCC = r'E:\Tools\msys64\ucrt64\bin\gcc.exe'
os.makedirs(out, exist_ok=True)
if b'leo_wifi_false_downs' in open(apply.C, 'rb').read():
    texts = {p: open(p, 'rb').read() for p in (apply.H, apply.C, apply.WIFI)}
    apply.build(True)
    print('already in the tree; undo would find all places')
else:
    texts = apply.build(False)
    back = dict(texts)
    for path, old, new in reversed(apply.EDITS):
        eol = b'\r\n' if back[path].count(b'\r\n') * 2 > back[path].count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', eol) for x in (new, old))
        assert back[path].count(a) == 1, (path, old[:60])
        back[path] = back[path].replace(a, b)
    assert all(open(p, 'rb').read() == t for p, t in back.items())
    print('undo round trip: OK')
for p, t in texts.items():
    with open(os.path.join(out, os.path.basename(p)), 'wb') as f:
        f.write(t)

with open(T + r'\association_fixture.c', encoding='utf-8') as f:
    fixture = f.read()
for a, b in (('int main(int argc,char **argv){', 'int association_main(int argc,char **argv){'),
             ('else if(cmd==23U){out[0]=2;out[5]=wrong_bssid?8:9;size=6;}',
              'else if(cmd==23U){if(!ap_attached){store32(out+12,0xffffffefU);store32(out,cmd);store32(out+8,flags|1U);wire_frame(0,out,16);return 1;}'
              'out[0]=2;out[5]=(uint8_t)ap_mac;size=6;}')):
    assert fixture.count(a) == 1, a
    fixture = fixture.replace(a, b)
with open(out + r'\fixture.inc', 'w', encoding='utf-8') as f:
    f.write(fixture)
# The stand-in grants 64 sends in all; the chip grants more with every frame. Needed for the long cases.
with open(T + r'\session_fixture.c', encoding='utf-8') as f:
    session = f.read()
assert session.count('bf_receive[9]=64;') == 1
with open(out + r'\session_fixture.c', 'w', encoding='utf-8') as f:
    f.write(session.replace('bf_receive[9]=64;', 'bf_receive[9]=(uint8_t)(bf_send[4]+33U);'))
env = dict(os.environ, PATH=os.path.dirname(GCC) + os.pathsep + os.environ['PATH'])
flags = [GCC, '-std=gnu99', '-Wall', '-Wextra', '-Wno-misleading-indentation', '-Darm=1', '-static', '-I' + out, '-I' + T, '-I' + A]
code = [out + r'\leo_wifi_sdio.c', A + 'leo_wifi_download.c']
failed = 0
with open(os.path.dirname(HERE) + r'\hold\hold_test.c', encoding='utf-8') as f:
    test = f.read()
cut = '    {\n        struct leo_wifi_short k'
assert test.count(cut) == 1
with open(HERE + r'\fix_test.inc', encoding='utf-8') as f:
    test = test[:test.index(cut)] + f.read()
with open(out + r'\fix_test.c', 'w', encoding='utf-8') as f:
    f.write(test)
subprocess.run(flags + [out + r'\fix_test.c'] + code + ['-o', out + r'\fix_test.exe'], env=env, check=True)
failed |= subprocess.run([out + r'\fix_test.exe'], env=env).returncode
subprocess.run(flags + [T + r'\association_fixture.c'] + code + ['-o', out + r'\association.exe'], env=env, check=True)
cases = 'open wpa unsupported keyfail timeout invalid scan badscan wrongssid reconnect faultsteps transport wrongbssid badie truncated'.split()
bad = [c for c in cases if subprocess.run([out + r'\association.exe', c], env=env).returncode]
print('association cases of the tree:', len(cases) - len(bad), 'of', len(cases), 'OK', bad or '')
failed |= bool(bad)

E, O = X + r'\BUILD\obj\EXPORT_HDRS', X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO\iokit\RELEASE'
defs = 'KERNEL KERNEL_PRIVATE XNU_KERNEL_PRIVATE PRIVATE DRIVER_PRIVATE __MACHO__=1 APPLE NeXT __APPLE_API_PRIVATE __APPLE_API_UNSTABLE ARM __arm__ ARCH_PRIVATE IOASSERT=0 BOARD_CONFIG_QSD8250_LEO ARM_BOARD_CONFIG_QSD8250_LEO'
for name in ('leo_wifi_sdio.c', 'IOS6LeoWiFiController.cpp'):
    lang = ['-x', 'c', '-std=gnu99'] if name.endswith('.c') else ['-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions', '-Wno-overloaded-virtual', '-Wno-inconsistent-missing-override']
    cmd = [CLANG, '-target', 'armv7-apple-ios6.0', '-fsyntax-only'] + lang + ['-fno-builtin', '-nostdinc', '-O2', '-Wall', '-Wno-deprecated-register',
           '-Wno-undef-prefix', '-Wno-unknown-warning-option', '-Wno-nullability-completeness'] + ['-D' + d for d in defs.split()]
    cmd += ['-I' + O, '-include', O + r'\meta_features.h']
    cmd += ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')]
    cmd += ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + r'\iokit']
    for d in (X + r'\osfmk\libsa', X + r'\osfmk', X + r'\bsd', A):
        cmd += ['-idirafter', d]
    r = subprocess.run(cmd + ['-iquote', out, '-iquote', X + r'\iokit', '-iquote', A, out + '\\' + name], capture_output=True, text=True)
    failed |= r.returncode
    print('\n'.join(x for x in r.stderr.splitlines() if ' error' in x or 'warning' in x)[:3000])
    print(name, 'phone syntax:', 'OK' if r.returncode == 0 else 'FAILED')
sys.exit('FAILED' if failed else print('ALL OK'))
