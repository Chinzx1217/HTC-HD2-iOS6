r"""check.py SCRATCH-DIR   for apply.py of this folder, before or after it is written: undo round trip, the scenes of steps2_main.inc against the made-up modem of
work\modem\modem_test.cpp, the older tests of calls and cell on the changed files, path_scene.inc (steps to data in one start), the phone compile of IOS6LeoAudio.cpp. Idle priority. Writes only into SCRATCH-DIR; the kernel tree is only read."""
import ctypes
import os
import re
import shlex
import subprocess
import sys
sys.dont_write_bytecode = True
ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
ctypes.windll.kernel32.SetErrorMode(0x8003)
HERE = os.path.dirname(os.path.abspath(__file__))
CELL = os.path.dirname(HERE)
W = os.path.dirname(CELL)
out = os.path.abspath(sys.argv[1])
os.makedirs(out + r'\libkern\crypto', exist_ok=True)
open(out + r'\libkern\crypto\md5.h', 'w').close()
sys.path.insert(0, HERE)
import apply  # noqa: E402

A = apply.A
texts = {n: apply.read(n) for n in apply.FILES}
base = {n: apply.change(True, n, b) for n, b in texts.items()} if b'stepsOn' in texts['IOS6LeoModem.h'] else texts
for n, b in base.items():
    new = apply.change(False, n, b)
    assert apply.change(True, n, new) == b
    open(os.path.join(out, n), 'wb').write(new)
print('undo round trip: OK', flush=True)
BIN = r'E:\Tools\msys64\ucrt64\bin'
env = dict(os.environ, PATH=BIN + os.pathsep + os.environ['PATH'])
t = open(A + r'\IOS6LeoAudio.cpp', encoding='utf-8').read().replace('\r\n', '\n')
part = t[t.index('#define ALOG('):t.index('/* Test only, leo_rr_bye=1.')]
part = part.replace('static uint64_t now_ns(void){', 'static uint64_t unused_now(void){', 1).replace('(absolutetime_to_nanoseconds)(mach_absolute_time(),&ns);', '')
part = part.replace('__asm__ __volatile__("dsb sy":::"memory");', '') + 'static void rr_restart(void){}\n'
open(out + r'\audio_part.inc', 'w').write('#define LEO_AUDIO_F_V1_FIFO 64\n#define LEO_AUDIO_F_HELLO_RX 2\n#define LEO_AUDIO_F_PMIC_SERVER 4\n' + part)


def swap(t, *pairs):
    for a, b in pairs:
        assert a in t, a
        t = t.replace(a, b)
    return t


ARG = 'if (!strcmp(n, "leo_modem"))'
src = swap(open(W + r'\modem\modem_test.cpp', encoding='utf-8').read(),
           (ARG, 'for (auto &a : args) if (a.first == n) { *v = a.second; return true; } ' + ARG),
           ('static int withModem = 1;', '#include <map>\nstatic std::map<std::string, int> args; static int withModem = 1; static uint32_t smsmAt; static uint64_t crashAt; static std::string crashOn, refuse; static bool crashOpen;'),
           ('static void peer()\n{\n', 'static uint32_t g(uint32_t); static void p(uint32_t, uint32_t); static bool ds_open();\nstatic void peer()\n{\n    if (crashOpen && ds_open()) { crashOpen = false; crashAt = clockNs + 300000000ULL; }\n    if (crashAt && clockNs >= crashAt) p(smsmAt + 4, g(smsmAt + 4) | 0x40);\n'),
           ('all.push_back(c);', 'all.push_back(c); if (c == crashOn) { crashAt = clockNs + 300000000ULL; continue; } if (c == refuse) { put(ds, "\\r\\nERROR\\r\\n"); continue; }'),
           ('c == "AT" ||', 'c == "AT" || c == "AT@BRIC=0" || c == "AT+CFUN=0" ||'), ('int main(', 'static bool ds_open() { return g(ds.ours) == 2; }\nstatic int old_main('))
open(out + r'\steps2.cpp', 'w', encoding='utf-8').write(src + open(HERE + r'\steps2_main.inc', encoding='utf-8').read())
subprocess.run([BIN + r'\g++.exe', '-std=c++17', '-O1', '-static', '-Wall', '-Wno-unused', '-Wno-misleading-indentation', '-Wno-format-truncation', '-DOSMemoryBarrier()=', '-I' + out, '-idirafter', A,
                out + r'\steps2.cpp', '-o', out + r'\steps2.exe'], env=env, check=True)
failed = 0
for arg in 'good off oldargs cell sick notwaiting refused crash1 crash2 crash3 crash4 crash5 crash6'.split():
    r = subprocess.run([out + r'\steps2.exe', arg], env=env, capture_output=True, text=True, timeout=60)
    bad = r.returncode or not r.stdout.rstrip().endswith('PASSED')
    failed |= bool(bad)
    print(arg, 'FAILED\n' + r.stdout[-3000:] if bad else 'passed', flush=True)
    if arg == 'crash4':
        print(r.stdout[-1500:])


# the older tests on the changed files. at_open() no longer opens, so for the old scenes alone (folder old) it does; path_scene.inc runs the real one.
def build(name, *more):
    subprocess.run([BIN + r'\g++.exe', '-std=c++17', '-O1', '-static', '-Wall', '-Wno-unused', '-Wno-misleading-indentation', '-Wno-format-truncation', '-D_GLIBCXX_ASSERTIONS', '-DOSMemoryBarrier()=',
                    *more, '-idirafter', A, '-o', out + '\\' + name + '.exe'], env=env, check=True)


def run(name, *scenes):
    global failed
    for arg in scenes:
        r = subprocess.run([out + '\\' + name + '.exe', arg], env=env, capture_output=True, text=True, timeout=300)
        bad = r.returncode or not r.stdout.rstrip().endswith('PASSED')
        failed |= bool(bad)
        print(name, arg, 'FAILED\n' + r.stdout[-3000:] if bad else 'passed', flush=True)


CALLS = CELL + r'\calls'
t = swap(open(CALLS + r'\test\test_calls.cpp', encoding='utf-8').read(), ('"../kernel/leo_calls.h"', '"leo_calls.h"'), ('"../leo_sms.h"', '"leo_sms.h"'))
open(out + r'\test_calls.cpp', 'w', encoding='utf-8').write(t)
build('test_calls', '-I' + out, '-I' + CALLS, '-I' + CALLS + r'\test', out + r'\test_calls.cpp')
run('test_calls', 'all')
t = swap(open(CELL + r'\modem\cell_test.cpp', encoding='utf-8').read(),
         ('#include "IOS6LeoCell.h"', '#include "IOS6LeoCell.h"\n#include "IOS6LeoCall.h"\n#include "modem_model.h"\nstatic Modem calls_; static bool callModel;'),
         ('static int mode = 2;', 'static void IOFree(void *p, size_t) { free(p); }\nstatic int mode = 2;'),
         ('if (!strcmp(n, "leo_modem"))', 'if (!strcmp(n, "leo_call")) { *v = 2; return true; } if (!strcmp(n, "leo_modem2")) { *v = 1; return true; } if (!strcmp(n, "leo_modem"))'),
         ('    ds.tx += "\\r\\n+CLIP:', '    if (!callModel) ds.tx += "\\r\\n+CLIP:'),
         ('ios6leo_modem_command("", emit)', 'ios6leo_modem_command(" yes", emit)'),
         ('static End ds, data;', 'static End ds, data, rpc;'), ('step(ds); step(data);', 'step(ds); step(data); step(rpc); rpc.rx.clear();'),
         ('static void nothing_held() { for (auto l : locks) if (l->held)',
          'static IOLock *mayHold;    // the audio lock while the RPC router opens\nstatic void nothing_held() { for (auto l : locks) if (l->held && l != mayHold)'),
         ('if (c == "AT" ||', 'if (c == "AT" || c == "AT@BRIC=0" ||'),
         ('else fail("the modem got', 'else if (callModel) { calls_.echo = false; calls_.time(clockNs / 1000000); calls_.command(c); } else fail("the modem got'),
         ('    for (size_t n; (n = ds.rx.find', '    calls_.time(clockNs / 1000000); if (calls_.waitingBody) { calls_.bytes(ds.rx); ds.rx.clear(); } ds.tx += calls_.out; calls_.out.clear();\n    for (size_t n; !calls_.waitingBody && (n = ds.rx.find'),
         ('int main(int c, char **v)', open(CALLS + r'\test\glue_scenes.inc', encoding='utf-8').read() + open(HERE + r'\path_scene.inc', encoding='utf-8').read() + '\nint main(int c, char **v)'),
         ('scene = c > 1 ? v[1] : "normal";', 'scene = c > 1 ? v[1] : "normal"; callModel = scene == "call" || scene == "path";'),
         ('modem_register(); cell_register();', 'modem_register(); cell_register(); call_register(); if (name == "path") return path_scene(); dsAllowed = true;'),
         ('    // what must be refused\n', '    if (name == "call") return call_scene();\n    // what must be refused\n'))
open(out + r'\cell_calls.cpp', 'w', encoding='utf-8').write(t)
INC = ['-I' + out, '-I' + CALLS + r'\test', '-I' + CALLS]
build('path', *INC, out + r'\cell_calls.cpp')
run('path', 'path')
os.makedirs(out + r'\old', exist_ok=True)
t = open(out + r'\IOS6LeoModem.h', encoding='utf-8', newline='').read()
open(out + r'\old\IOS6LeoModem.h', 'w', encoding='utf-8', newline='').write(swap(t, ('return dsAllowed&&!modem_reset()&&chAt.ready&&chan_is_open(&chAt);', 'return !modem_reset()&&chan_open(&chAt,"DS",0,2000);')))
os.replace(out + r'\cell_calls.cpp', out + r'\old\cell_calls.cpp')    # a quoted include looks beside the source first
build('cell_old', *INC, out + r'\old\cell_calls.cpp')
src = open(CELL + r'\radio\check.py', encoding='utf-8').read()
run('cell_old', 'call', *''.join(re.findall(r"'([^']*)'", src[src.index('SCENES = ('):src.index(').split()')])).split())
X, src = apply.X, open(CELL + r'\modem\check.py', encoding='utf-8').read()
src = src[src.index('    X, E = apply.X'):src.index("sys.exit('FAILED'")].replace(", 'IOS6LeoUSBSerial.cpp', 'kern_exec.c'", ',')
src = src.replace("re.search('[Cc]ell', x)", "re.search('[Cc]ell|[Cc]all|odem', x)")
open(out + r'\IOS6LeoAudio.cpp', 'wb').write(open(A + r'\IOS6LeoAudio.cpp', 'rb').read())
g = dict(apply=apply, os=os, re=re, shlex=shlex, subprocess=subprocess, out=out, failed=0)
exec('if 1:\n' + src, g)
failed |= g['failed']
sys.exit('FAILED' if failed else print('ALL OK'))
