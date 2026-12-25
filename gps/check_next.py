"""check_next.py SCRATCH-DIR   apply_next.py on a copy and back, gps_test.cpp with the changed driver (old cases, a silent receiver, the time),
and the phone compile of IOS6LeoAudio.cpp. Reads the kernel tree only, writes only into SCRATCH-DIR. Idle, one compiler at a time."""
import ctypes
import os
import re
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, H)
import apply_next as patch  # noqa: E402

W, A, out = patch.W, patch.A.rstrip('\\'), os.path.abspath(sys.argv[1])
X, FLAGS = W + r'\xnu-hd2\xnu', 0x40 | 0x08000000
sys.argv[1:] = ['out', out]
patch.main()
texts = patch.build()
for path, old, new in reversed(patch.EDITS):
    eol = b'\r\n' if texts[path].count(b'\r\n') * 2 > texts[path].count(b'\n') else b'\n'
    a, b = new.encode().replace(b'\n', eol), old.encode().replace(b'\n', eol)
    assert texts[path].count(a) == 1, old[:60]
    texts[path] = texts[path].replace(a, b)
assert all(patch.read(p) == t for p, t in texts.items())
print('and back: exactly as before')


def once(t, a, b):
    assert t.count(a) == 1, (t.count(a), a[:70])
    return t.replace(a, b)


t = open(A + r'\IOS6LeoAudio.cpp', encoding='utf-8').read().replace('\r\n', '\n')
part = t[t.index('#define ALOG('):t.index('/* Test only, leo_rr_bye=1.')]
part = part.replace('static uint64_t now_ns(void){', 'static uint64_t unused_now(void){', 1).replace('(absolutetime_to_nanoseconds)(mach_absolute_time(),&ns);', '')
part = part.replace('__asm__ __volatile__("dsb sy":::"memory");', '') + 'static void rr_restart(void){}\n'
with open(out + r'\audio_part.inc', 'w') as f:
    f.write('#define LEO_AUDIO_F_V1_FIFO 64\n#define LEO_AUDIO_F_HELLO_RX 2\n#define LEO_AUDIO_F_PMIC_SERVER 4\n' + part)

# the made-up modem: knows the time call, can fall silent
m = open(W + r'\modem\modem_test.cpp', encoding='utf-8').read().replace('\r\n', '\n')
m = once(m, 'proc != 11 && proc != 12 && sw(w[11]) != clientId', 'proc != 11 && proc != 12 && proc != 0x1e && sw(w[11]) != clientId')
m = once(m, '        if (proc == 12) receiver = false;\n', '''        if (proc == 12) receiver = false;
        if (proc == 0x1e) { timeCalls++; if (receiver || h[5] != 4 + 40 + 36 || sw(w[12]) != clientId || sw(w[14]) != 1 || ((uint64_t)sw(w[15]) << 32 | sw(w[16])) != 1798200000123ULL || sw(w[18]) != 1 || sw(w[19]) != 1) { puts("FAIL time call"); exit(1); } }
''')
m = once(m, 'typedef uint32_t UInt32;', '#define OSMemoryBarrier() ((void)0)\ntypedef uint32_t UInt32;')
m = once(m, 'static bool stopSoon;', 'static unsigned timeCalls; static uint64_t silentFrom, silentTo;\nstatic bool stopSoon;')
m = once(m, '    if (receiver && clockNs >= tick + 1000000000ULL) {', '    if (receiver && clockNs >= silentFrom && clockNs < silentTo) tick = clockNs;\n    else if (receiver && clockNs >= tick + 1000000000ULL) {')
with open(out + r'\modem_test.cpp', 'w', encoding='utf-8') as f:
    f.write(m)

g = open(H + r'\gps_test.cpp', encoding='utf-8').read().replace('\r\n', '\n')
g = once(g, 'static bool gps_argn(const char *n, int *v, unsigned) {', '''typedef uint32_t clock_sec_t, clock_usec_t; static uint32_t wall = 1798200000U; static int giveTime;
static void clock_get_calendar_microtime(clock_sec_t *s, clock_usec_t *u) { *s = wall; *u = 123456; }
static bool gps_argn(const char *n, int *v, unsigned) { if (!strcmp(n, "leo_gps_time") && giveTime) { *v = 1; return true; }''')
g = once(g, '    modem_register(); gps_register(); gps_start_worker();\n', '    giveTime = mode == "time" || mode == "oldclock"; if (mode == "oldclock") wall = 1262304000U;\n    modem_register(); gps_register(); gps_start_worker();\n')
g = once(g, 's > 719 && s < 730', 's > 1019 && s < 1030')
g = once(g, 'has(cmd(""), "waits before the next try");', 'has(cmd(""), "waits before the next try"); has(cmd(" log"), "by iOS"); has(outText, "position after 0,");')
g = once(g, '    } else if (mode == "restart") {', '''    } else if (mode == "silent") { // sentences stop for good at 12 s; the second session gets them again
        silentFrom = clockNs + 12000000000ULL; silentTo = silentFrom + 33000000000ULL; uint64_t t = clockNs; round_(); double s = (clockNs - t) / 1e9; printf("round took %.1f s\\n", s);
        check(gpsNow.error == -15 && gps_wanted() && s > 42 && s < 52, "silence not noticed"); pairs = 0; in(20, shut); round_(); check(pairs > 5, "no positions after the silence");
        has(cmd(" log"), "run 1:"); has(outText, "error -15"); has(outText, "run 2:"); has(outText, "error 0"); for (const char *x : {"0102", "00304", "101112"}) has(outText, x, false);
    } else if (mode == "stall") { // the phone stands still for 50 s: that is not the receiver's silence
        in(12, [] { clockNs += 50000000000ULL; }); in(80, shut); round_(); check(gpsNow.error == 0 && pairs > 5, "stall taken for silence"); has(cmd(" log"), "longest stop 50");
    } else if (mode == "ring") {
        in(1, shut); for (int i = 0; i < 11; i++) { ios6leo_gps_node_open(true); plan.clear(); in(4, shut); round_(); }
        cmd(" log"); has(outText, "run 11:"); has(outText, "run 4:"); has(outText, "run 3:", false);
    } else if (mode == "restart") {''')
g = once(g, 'check(offAt - closedAt < 1000000000ULL && procs.back() == 3 && procs[0] == 2, "not stopped cleanly");',
         'check(offAt - closedAt < 1000000000ULL && procs.back() == 3 && procs[0] == 2, "not stopped cleanly"); check(timeCalls == (mode == "time"), "time given, or not given"); { std::string l = cmd(" log"); has(l, mode == "time" ? "time given 1" : "time given 0"); has(l, "error 0"); for (const char *x : {"0102", "00304", "101112", "12.3"}) has(l, x, false); }')
with open(out + r'\gps_test_next.cpp', 'w', encoding='utf-8') as f:
    f.write(g)

GXX = r'E:\Tools\msys64\ucrt64\bin\g++.exe'
env = dict(os.environ, PATH=os.path.dirname(GXX) + os.pathsep + os.environ['SystemRoot'] + r'\system32')
exe, bad = out + r'\gps_test_next.exe', 0
subprocess.run([GXX, '-std=c++17', '-static', '-Wall', '-Wno-unused', '-Wno-format-truncation', '-I' + out, '-I' + A, out + r'\gps_test_next.cpp', '-o', exe],
               env=env, check=True, creationflags=FLAGS)
for mode in 'normal moving off busy hdop void guess late full never nogps restart disabled modem1 silent stall ring time oldclock'.split():
    r = subprocess.run([exe, mode], env=env, creationflags=FLAGS, capture_output=True, text=True, timeout=200)
    lines = r.stdout.splitlines()
    print(mode, lines[-1] if lines else 'NOTHING', *[x for x in lines if 'FAIL ' in x or (mode in ('silent', 'time') and x.startswith('gps run'))], sep=' | ')
    bad |= r.returncode

R, E = X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO', X + r'\BUILD\obj\EXPORT_HDRS'
O = R + r'\iokit\RELEASE'
CLANG = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe'
defs = 'KERNEL KERNEL_PRIVATE XNU_KERNEL_PRIVATE PRIVATE DRIVER_PRIVATE __MACHO__=1 APPLE NeXT __APPLE_API_PRIVATE __APPLE_API_UNSTABLE ARM __arm__ ARCH_PRIVATE IOASSERT=0 BOARD_CONFIG_QSD8250_LEO ARM_BOARD_CONFIG_QSD8250_LEO'
with open(A + r'\IOS6LeoAudio.cpp', 'rb') as f, open(out + r'\IOS6LeoAudio.cpp', 'wb') as h:
    h.write(f.read())
cmd = [CLANG, '-target', 'armv7-apple-ios6.0', '-c', '-o', out + r'\IOS6LeoAudio.cpp.o', '-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions',
       '-Wno-overloaded-virtual', '-Wno-inconsistent-missing-override', '-fno-builtin', '-nostdinc', '-O2', '-Wall', '-Wno-deprecated-register',
       '-Wno-undef-prefix', '-Wno-unknown-warning-option', '-Wno-nullability-completeness'] + ['-D' + d for d in defs.split()]
cmd += ['-I' + O, '-include', O + r'\meta_features.h']
cmd += ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')]
cmd += ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + r'\iokit']
for d in (X + r'\osfmk\libsa', X + r'\osfmk', X + r'\bsd', A, R + r'\osfmk\RELEASE'):
    cmd += ['-idirafter', d]
r = subprocess.run(cmd + ['-iquote', out, '-iquote', X + r'\iokit', '-iquote', A, out + r'\IOS6LeoAudio.cpp'], capture_output=True, text=True, creationflags=FLAGS)
print('\n'.join(x for x in r.stderr.splitlines() if ' error' in x or ('warning' in x and re.search('[Gg]ps|GPS', x)))[:3000])
print('phone compile:', 'OK' if r.returncode == 0 else 'FAILED')
bad |= r.returncode
print('FAILED' if bad else 'ALL OK')
sys.exit(bad)
