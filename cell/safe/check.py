"""check.py SCRATCH-DIR   for apply.py of this folder, before it is written: undo round trip, the new scenes (step_main.inc), the old scenes of modem and
cell with leo_at=1, the phone compile. Idle priority. Writes only into SCRATCH-DIR."""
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
out = os.path.abspath(sys.argv[1])
os.makedirs(out + r'\libkern\crypto', exist_ok=True)
sys.path.insert(0, HERE)
import apply  # noqa: E402

A, new = apply.A, apply.change(False)
for p, t in new.items():
    open(os.path.join(out, os.path.basename(p)), 'wb').write(t)
assert all(open(p, 'rb').read() == t for p, t in apply.change(True, lambda p: new[p]).items())
print('undo round trip: OK', flush=True)
BIN = r'E:\Tools\msys64\ucrt64\bin'
env = dict(os.environ, PATH=BIN + os.pathsep + os.environ['PATH'])
t = open(A + r'\IOS6LeoAudio.cpp', encoding='utf-8').read().replace('\r\n', '\n')
part = t[t.index('#define ALOG('):t.index('/* Test only, leo_rr_bye=1.')]
part = part.replace('static uint64_t now_ns(void){', 'static uint64_t unused_now(void){', 1).replace('(absolutetime_to_nanoseconds)(mach_absolute_time(),&ns);', '')
part = part.replace('__asm__ __volatile__("dsb sy":::"memory");', '') + 'static void rr_restart(void){}\n'
open(out + r'\audio_part.inc', 'w').write('#define LEO_AUDIO_F_V1_FIFO 64\n#define LEO_AUDIO_F_HELLO_RX 2\n#define LEO_AUDIO_F_PMIC_SERVER 4\n' + part)
open(out + r'\libkern\crypto\md5.h', 'w').close()


def swap(t, *pairs):
    for a, b in pairs:
        assert a in t, a
        t = t.replace(a, b)
    return t


def build(name, text, *more):
    open(out + '\\' + name + '.cpp', 'w', encoding='utf-8').write(text)
    subprocess.run([BIN + r'\g++.exe', '-std=c++17', '-O1', '-static', '-Wall', '-Wno-unused', '-Wno-misleading-indentation', '-Wno-format-truncation', '-DOSMemoryBarrier()=', *more, '-I' + out, '-idirafter', A,
                    out + '\\' + name + '.cpp', '-o', out + '\\' + name + '.exe'], env=env, check=True)


failed = 0


def run(name, scenes):
    global failed
    for arg in scenes.split():
        r = subprocess.run([out + '\\' + name + '.exe', arg], env=env, capture_output=True, text=True, timeout=300)
        bad = r.returncode or not r.stdout.rstrip().endswith('PASSED')
        failed |= bool(bad)
        print(name, arg, 'FAILED\n' + r.stdout[-3000:] if bad else 'passed', flush=True)


old = open(os.path.dirname(CELL) + r'\modem\modem_test.cpp', encoding='utf-8').read()
ARG = 'if (!strcmp(n, "leo_modem"))'
modem = swap(old, (ARG, 'if (!strcmp(n, "leo_at")) { *v = 1; return true; } ' + ARG), ('run("")', 'run(" yes")'), ('ios6leo_modem_command("", emit)', 'ios6leo_modem_command(" yes", emit)'))
build('modem_old', modem)
run('modem_old', 'normal off nosim nogps stop dead disabled')
step = swap(old, (ARG, 'if (!strcmp(n, "leo_at")) { *v = withAt; return withAt != 0; } if (!strcmp(n, "leo_cell")) { *v = withCell; return withCell != 0; } ' + ARG),
            ('static int withModem = 1;', 'static int withModem = 1, withAt, withCell; static uint32_t smsmAt; static uint64_t crashAt; static std::string crashOn; static bool crashOpen;'),
            ('static void peer()\n{\n', 'static uint32_t g(uint32_t); static void p(uint32_t, uint32_t); static bool ds_open();\nstatic void peer()\n{\n    if (crashOpen && ds_open()) { crashOpen = false; crashAt = clockNs + 300000000ULL; }\n    if (crashAt && clockNs >= crashAt) p(smsmAt + 4, g(smsmAt + 4) | 0x40);\n'),
            ('all.push_back(c);', 'all.push_back(c); if (c == crashOn) { crashAt = clockNs + 300000000ULL; continue; }'),
            ('c == "AT" ||', 'c == "AT" || c == "AT@BRIC=0" || c == "AT+CFUN=0" ||'), ('int main(', 'static bool ds_open() { return g(ds.ours) == 2; }\nstatic int old_main('))
build('step', step + open(HERE + r'\step_main.inc', encoding='utf-8').read())
run('step', 'good skip3 crash1 crash2 crash3 crash4 crash5 crash6 mode2 mode3 cell')
old = open(CELL + r'\modem\cell_test.cpp', encoding='utf-8').read()
cell = swap(old, ('if (!strcmp(n, "leo_cell"))', 'if (!strcmp(n, "leo_at")) { *v = 1; return true; } if (!strcmp(n, "leo_cell"))'), ('ios6leo_modem_command("", emit)', 'ios6leo_modem_command(" yes", emit)'))
build('cell_old', cell, '-DCALLS')
src = open(CELL + r'\radio\check.py', encoding='utf-8').read()
run('cell_old', ''.join(re.findall(r"'([^']*)'", src[src.index('SCENES = ('):src.index(').split()')])))
X, src = apply.X, open(CELL + r'\modem\check.py', encoding='utf-8').read()
src = src[src.index("    X, E = apply.X"):src.index("sys.exit('FAILED'")].replace(", 'IOS6LeoUSBSerial.cpp', 'kern_exec.c'", ',')
src = src.replace("re.search('[Cc]ell', x)", "re.search('[Cc]ell|odem', x)")
open(out + r'\IOS6LeoAudio.cpp', 'wb').write(open(A + r'\IOS6LeoAudio.cpp', 'rb').read())
g = dict(apply=apply, os=os, re=re, shlex=shlex, subprocess=subprocess, out=out, failed=0)
exec('if 1:\n' + src, g)
failed |= g['failed']
sys.exit('FAILED' if failed else print('ALL OK'))
