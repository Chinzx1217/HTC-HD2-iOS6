"""check2.py SCRATCH-DIR [pc|phone]   for apply2.py, before it is written: undo round trip, every scene of cell_test.cpp on copies of the tree's files,
the phone compile of the two changed files. Idle priority. Writes only into SCRATCH-DIR."""
import os
import subprocess
import sys
sys.dont_write_bytecode = True
import ctypes
ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
ctypes.windll.kernel32.SetErrorMode(0x8003)
HERE = os.path.dirname(os.path.abspath(__file__))
out = os.path.abspath(sys.argv[1])
os.makedirs(out + r'\libkern\crypto', exist_ok=True)
sys.path.insert(0, HERE)
import apply2  # noqa: E402

A, new = apply2.A, apply2.change(False)
for p, t in new.items():
    open(os.path.join(out, os.path.basename(p)), 'wb').write(t)
real, apply2.A = apply2.A, out
back = apply2.change(True)
apply2.A = real
assert all(open(p, 'rb').read() == back[os.path.join(out, os.path.basename(p))] for p in new)
print('undo round trip: OK', flush=True)
BIN = r'E:\Tools\msys64\ucrt64\bin'
env = dict(os.environ, PATH=BIN + os.pathsep + os.environ['PATH'])
t = open(A + r'\IOS6LeoAudio.cpp', encoding='utf-8').read().replace('\r\n', '\n')
part = t[t.index('#define ALOG('):t.index('/* Test only, leo_rr_bye=1.')]
part = part.replace('static uint64_t now_ns(void){', 'static uint64_t unused_now(void){', 1).replace('(absolutetime_to_nanoseconds)(mach_absolute_time(),&ns);', '')
part = part.replace('__asm__ __volatile__("dsb sy":::"memory");', '') + 'static void rr_restart(void){}\n'
open(out + r'\audio_part.inc', 'w').write('#define LEO_AUDIO_F_V1_FIFO 64\n#define LEO_AUDIO_F_HELLO_RX 2\n#define LEO_AUDIO_F_PMIC_SERVER 4\n' + part)
open(out + r'\libkern\crypto\md5.h', 'w').close()
failed = 0
SCENES = ('gate late starting busy searching nopower locked locked2 denied nowhere attach picked silentmodem absent ask normal packets slow short nooptions vj pap chap mschap '
          'nodns latedns mute noise impatient radio off0 dead nosim pin roaming refuse nochannel badlogin silent noaddress').split()
if sys.argv[2:] != ['phone']:
    subprocess.run([BIN + r'\g++.exe', '-std=c++17', '-O1', '-static', '-Wall', '-Wno-unused', '-Wno-misleading-indentation', '-DOSMemoryBarrier()=', '-DCALLS', '-I' + out, '-idirafter', A,
                    HERE + r'\cell_test.cpp', '-o', out + r'\cell_test.exe'], env=env, check=True)
    for arg in SCENES:
        r = subprocess.run([out + r'\cell_test.exe', arg], env=env, capture_output=True, text=True, timeout=300)
        bad = r.returncode or not r.stdout.rstrip().endswith('PASSED')
        failed |= bool(bad)
        verdict = [x for x in r.stdout.splitlines() if x.startswith(('RESULT', 'NEXT'))]
        print(arg, 'FAILED\n' + r.stdout[-3000:] if bad else 'passed ' + ' '.join(verdict), flush=True)
if sys.argv[2:] != ['pc']:
    X, src = os.path.normpath(apply2.X), open(HERE + r'\check.py', encoding='utf-8').read()
    src = src[src.index("    X, E = apply.X"):src.index("sys.exit('FAILED'")]
    import re
    import shlex

    class apply:
        pass
    apply.X, apply.A = X, A + '\\'
    code = 'if 1:\n' + src.replace("'IOS6LeoUSBSerial.cpp', 'kern_exec.c'", "'IOS6LeoUSBSerial.cpp'")
    open(out + r'\IOS6LeoAudio.cpp', 'wb').write(open(A + r'\IOS6LeoAudio.cpp', 'rb').read())
    g = dict(apply=apply, os=os, re=re, shlex=shlex, subprocess=subprocess, out=out, failed=0)
    exec(code, g)
    failed |= g['failed']
sys.exit('FAILED' if failed else print('ALL OK'))
