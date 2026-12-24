"""check_gps.py SCRATCH-DIR [compile]   apply_gps.py on a copy of the texts and back, the GPS agent's own PC test with the switch added.
compile: also the phone compile of the two files. Reads the kernel tree only, writes only into SCRATCH-DIR. Idle, one compiler at a time."""
import ctypes
import os
import re
import shlex
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
K = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [K, os.path.dirname(os.path.dirname(K)) + r'\tools']
import apply_gps as patch  # noqa: E402
import buildlock  # noqa: E402
if buildlock.held():
    sys.exit('out\\BUILD.lock is there')
W, X, A, out = patch.W, patch.X, patch.A.rstrip('\\'), os.path.abspath(sys.argv[1])
FLAGS = 0x40 | 0x08000000
sys.argv[1:], more = ['out', out], sys.argv[2:]
patch.main()
texts = patch.build(False)
for path, old, new in reversed(patch.EDITS):
    eol = b'\r\n' if texts[path].count(b'\r\n') * 2 > texts[path].count(b'\n') else b'\n'
    a, b = new.encode().replace(b'\n', eol), old.encode().replace(b'\n', eol)
    assert texts[path].count(a) == 1
    texts[path] = texts[path].replace(a, b)
assert all(patch.read(p) == t for p, t in texts.items())
print('and back: exactly as before')

# gps\\gps_test.cpp with the patched driver and, after its own checks by hand, the switch
t = open(X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform\IOS6LeoAudio.cpp', encoding='utf-8').read().replace('\r\n', '\n')
part = t[t.index('#define ALOG('):t.index('/* Test only, leo_rr_bye=1.')]
part = part.replace('static uint64_t now_ns(void){', 'static uint64_t unused_now(void){', 1).replace('(absolutetime_to_nanoseconds)(mach_absolute_time(),&ns);', '')
part = part.replace('__asm__ __volatile__("dsb sy":::"memory");', '') + 'static void rr_restart(void){}\n'
with open(out + r'\audio_part.inc', 'w') as f:
    f.write('#define LEO_AUDIO_F_V1_FIFO 64\n#define LEO_AUDIO_F_HELLO_RX 2\n#define LEO_AUDIO_F_PMIC_SERVER 4\n' + part)
test = open(W + r'\gps\gps_test.cpp', encoding='utf-8').read().replace('\r\n', '\n')
last = 'cmd(" on 5"); check(gps_wanted(), "on"); cmd(" off"); check(!gps_wanted(), "off"); cmd(" auto");\n'
begin = '\nint main('
assert test.count(last) == 1 and test.count(begin) == 1
test = test.replace(begin, '''
static leo_gps_state seen20;
static void node_look() { ios6leo_gps_state(&seen20); }
static void node_off() { leo_gps_set s = {1, 0, 9}; if (ios6leo_gps_set(&s)) { puts("FAIL off refused"); exit(1); } }
static void node_test()
{
    leo_gps_state s; leo_gps_set on = {1, 1, 7}, wrong = {1, 2, 7}, far = {1, 1, 0x40000000};
    ios6leo_gps_state(&s);
    check(s.version == 1 && s.have == 3 && !s.on && !s.left && s.state == LEO_GPS_OFF && !s.served && !s.listed, "node before use");
    check(ios6leo_gps_set(&wrong) && ios6leo_gps_set(&far) && !gps_wanted(), "wrong values taken");
    outText.clear(); unsigned before = pairs; check(!ios6leo_gps_set(&on) && gps_wanted(), "node on");
    ios6leo_gps_state(&s); check(s.on == 1 && s.left > 898 && s.left <= 901 && s.seen == 7 && s.served, "node state after on");
    in(20, node_look); in(40, node_off); uint64_t t = clockNs; round_();
    printf("node: state %u listed %u heard %u used %u best %u seconds %u left %u\\n", seen20.state, seen20.listed, seen20.heard, seen20.used, seen20.best, seen20.seconds, seen20.left);
    check(seen20.state == LEO_GPS_FIX && seen20.listed == 7 && seen20.heard > 0 && seen20.heard < 7 && seen20.used == 5 && seen20.best >= 45 && seen20.seconds > 10 && seen20.left < 890, "node while it runs");
    check(clockNs - t < 45000000000ULL && !gps_wanted(), "node off"); check(outText.empty(), "the switch writes to the console");
    ios6leo_gps_state(&s); check(!s.on && s.state == LEO_GPS_OFF && s.seen == 9 && !s.listed && !s.used && !s.best && !s.seconds, "numbers left after off");
    on.seen = 11; ios6leo_gps_set(&on); t = clockNs; round_(); check(clockNs - t > 895000000000ULL && clockNs - t < 910000000000ULL && !gps_wanted(), "ends by itself after 15 minutes");
    leo_gps_set same = {1, 1, 13}; ios6leo_gps_set(&on); uint64_t until = gpsManualUntil; clockNs += 1000000000ULL; ios6leo_gps_set(&same); check(gpsManualUntil == until, "on while on changes the end"); node_off();
    check(gpsNode == 0 && !gpsHold, "the switch touched what iOS uses"); (void)before;
}
int main(''').replace(last, last + '            node_test();\n').replace(
    'has(cmd(" on"), "needs leo_gps=1");', 'has(cmd(" on"), "needs leo_gps=1"); { leo_gps_state s; ios6leo_gps_state(&s); leo_gps_set w = {1, 1, 3}; check(s.version == 1 && !s.have && ios6leo_gps_set(&w), "node without leo_gps"); }')
assert 'node without leo_gps' in test
with open(out + r'\gps_node_test.cpp', 'w', encoding='utf-8') as f:
    f.write(test)
GXX = r'E:\Tools\msys64\ucrt64\bin\g++.exe'
env = dict(os.environ, PATH=os.path.dirname(GXX) + os.pathsep + os.environ['SystemRoot'] + r'\system32')
exe, bad = out + r'\gps_node_test.exe', 0
subprocess.run([GXX, '-std=c++17', '-static', '-Wall', '-Wno-unused', '-Wno-format-truncation', '-I' + out, '-I' + A, '-I' + W + r'\modem', out + r'\gps_node_test.cpp', '-o', exe],
               env=env, check=True, creationflags=FLAGS)
for mode in 'normal moving off busy hdop void guess late full never nogps restart disabled modem1'.split():
    r = subprocess.run([exe, mode], env=env, creationflags=FLAGS, capture_output=True, text=True, timeout=100)
    lines = r.stdout.splitlines()
    print(mode, lines[-1] if lines else 'NOTHING', *[x for x in lines if 'FAIL' in x or x.startswith('node:')], sep=' | ')
    bad |= r.returncode
if more == ['compile']:
    R, E = X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO', X + r'\BUILD\obj\EXPORT_HDRS'
    CLANG = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe'
    defs = 'KERNEL KERNEL_PRIVATE XNU_KERNEL_PRIVATE PRIVATE DRIVER_PRIVATE __MACHO__=1 APPLE NeXT __APPLE_API_PRIVATE __APPLE_API_UNSTABLE ARM __arm__ ARCH_PRIVATE IOASSERT=0 BOARD_CONFIG_QSD8250_LEO ARM_BOARD_CONFIG_QSD8250_LEO'
    # the .cpp itself is not changed, only what it includes; the changed header stands first in the search
    with open(A + r'\IOS6LeoAudio.cpp', 'rb') as f, open(out + r'\IOS6LeoAudio.cpp', 'wb') as g:
        g.write(f.read())
    for name in ('IOS6LeoAudio.cpp', 'kern_exec.c'):
        c = name.endswith('.c')
        O = R + (r'\bsd' if c else r'\iokit') + r'\RELEASE'
        cmd = [CLANG, '-target', 'armv7-apple-ios6.0', '-c', '-o', out + '\\' + name + '.o']
        cmd += ['-x', 'c', '-std=gnu99'] if c else ['-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions', '-Wno-overloaded-virtual', '-Wno-inconsistent-missing-override']
        cmd += ['-fno-builtin', '-nostdinc', '-O2', '-Wall', '-Wno-deprecated-register', '-Wno-undef-prefix', '-Wno-unknown-warning-option', '-Wno-nullability-completeness']
        cmd += ['-D' + d for d in defs.split()]
        if c:
            cmd += ['-DBSD_KERNEL_PRIVATE', '-DBSD_BUILD', '-Darm', '-D__ARM__', '-Wno-incompatible-library-redeclaration']
            m = re.search(r'^IDENT=(.*)', open(O + r'\Makefile').read(), re.M)
            cmd += shlex.split(m.group(1)) if m else []
        cmd += ['-I' + O, '-include', O + r'\meta_features.h'] + (['-I' + X + r'\bsd'] if c else [])
        cmd += ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')]
        cmd += ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + r'\iokit']
        for d in (X + r'\osfmk\libsa', X + r'\osfmk', X + r'\bsd', A, R + r'\osfmk\RELEASE'):
            cmd += ['-idirafter', d]
        r = subprocess.run(cmd + ['-iquote', out, '-iquote', X + (r'\bsd\kern' if c else r'\iokit'), '-iquote', A, out + '\\' + name], capture_output=True, text=True, creationflags=FLAGS)
        print('\n'.join(x for x in r.stderr.splitlines() if ' error' in x or ('warning' in x and re.search('[Gg]ps|GPS', x)))[:3000])
        print(name, 'phone compile:', 'OK' if r.returncode == 0 else 'FAILED')
        bad |= r.returncode
print('FAILED' if bad else 'ALL OK')
sys.exit(bad)
