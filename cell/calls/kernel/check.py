"""check.py SCRATCH-DIR [pc|phone]   the kernel side of calls and messages, before anything is written into the tree.
Applies W\\cell\\modem, W\\cell\\ios\\kernel (unless they are already in the tree) and this apply.py IN MEMORY, puts the changed files into
SCRATCH-DIR, checks the undo, runs the PC tests (made-up modem, made-up DSP, all older scenes of cell_test.cpp with the calls built in)
and the phone compile. Writes only into SCRATCH-DIR. Idle priority, one compiler at a time."""
import ctypes
import importlib.util
import os
import re
import shutil
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
ctypes.windll.kernel32.SetErrorMode(0x8003)
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
CALLS = os.path.dirname(HERE)
CELL = os.path.dirname(CALLS)
TEST = CALLS + r'\test'
out = os.path.abspath(sys.argv[1])
os.makedirs(out + r'\libkern\crypto', exist_ok=True)
open(out + r'\libkern\crypto\md5.h', 'w').close()


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


modem, net, mine = load('modem', CELL + r'\modem\apply.py'), load('net', CELL + r'\ios\kernel\apply.py'), load('mine', HERE + r'\apply.py')
texts, extra = {}, []
for a in (modem, net):
    if all(os.path.exists(n) for n, _ in a.NEW):
        print(a.__file__, 'is in the tree already')
        continue
    for n, s in a.NEW:
        with open(s, 'rb') as f:
            data = f.read()
        extra.append((n, data))
        if n == mine.CELL:
            texts[n] = data
    texts = a.change(texts, False)
before = dict(texts)
after = mine.change(dict(texts), False)
back = mine.change(dict(after), True)
assert all(back[p] == (before[p] if p in before else open(p, 'rb').read()) for p in back)
print('undo round trip: OK', flush=True)
for n, data in extra + [(n, open(s, 'rb').read()) for n, s in mine.NEW] + list(after.items()):
    with open(os.path.join(out, os.path.basename(n)), 'wb') as f:
        f.write(data)

BIN = r'E:\Tools\msys64\ucrt64\bin'
env = dict(os.environ, PATH=BIN + os.pathsep + os.environ['PATH'])
audio = open(out + r'\IOS6LeoAudio.cpp', encoding='utf-8').read().replace('\r\n', '\n')
failed = []


def cxx(src, exe, *more):
    subprocess.run([BIN + r'\g++.exe', '-std=c++17', '-O1', '-static', '-Wall', '-Wno-unused', '-Wno-misleading-indentation', '-D_GLIBCXX_ASSERTIONS', '-I' + out, *more, src, '-o', out + '\\' + exe], env=env, check=True)


def run(exe, *args):
    try:
        r = subprocess.run([out + '\\' + exe, *args], env=env, capture_output=True, text=True, timeout=600)
        ok, text = not r.returncode and r.stdout.rstrip().endswith('PASSED'), r.stdout
    except subprocess.TimeoutExpired:
        ok, text = False, 'TIMEOUT'
    print(exe, *args, 'passed' if ok else 'FAILED\n' + text[-3000:], flush=True)
    if not ok:
        failed.append(exe)


if sys.argv[2:] != ['phone']:
    cxx(TEST + r'\test_sms.cpp', 'test_sms.exe', '-I' + CALLS)
    run('test_sms.exe')
    cxx(TEST + r'\test_calls.cpp', 'test_calls.exe', '-I' + CALLS)
    run('test_calls.exe')
    with open(out + r'\voice_defs.inc', 'w') as f:       # the numbers of the real file
        f.write('\n'.join(x for x in audio.split('\n') if re.match(r'#define (IOCTL_|DEVICE_|ADIE_PATH_)|enum\{(DAL_OP_OPEN|ADIE_OP_|PCOM_CLK)', x)) + '\nenum{LEO_AUDIO_E_CLOCK=-1,LEO_AUDIO_E_CODEC=-2,LEO_AUDIO_E_ROUTE=-3,LEO_AUDIO_E_CONTROL=-4};\n')
    with open(out + r'\voice_part.inc', 'w') as f:
        for head in (r'struct LeoRun\{.*\};\n', r'static void amp_enable\((?s:.*?)\n\}\n', r'static void teardown\((?s:.*?)\n\}\n'):
            f.write(re.search(head, audio).group(0))
    shutil.copy(TEST + r'\test_voice.cpp', out)
    cxx(TEST + r'\test_voice.cpp', 'test_voice.exe')
    run('test_voice.exe')

    # as in W\cell\modem\check.py
    part = audio[audio.index('#define ALOG('):audio.index('/* Test only, leo_rr_bye=1.')]
    part = part.replace('static uint64_t now_ns(void){', 'static uint64_t unused_now(void){', 1).replace('(absolutetime_to_nanoseconds)(mach_absolute_time(),&ns);', '')
    part = part.replace('__asm__ __volatile__("dsb sy":::"memory");', '') + 'static void rr_restart(void){}\n'
    with open(out + r'\audio_part.inc', 'w') as f:
        f.write('#define LEO_AUDIO_F_V1_FIFO 64\n#define LEO_AUDIO_F_HELLO_RX 2\n#define LEO_AUDIO_F_PMIC_SERVER 4\n' + part)
    t = open(CELL + r'\modem\cell_test.cpp', encoding='utf-8').read()
    for a, b in ((r'#include "IOS6LeoCell.h"', '#include "IOS6LeoCell.h"\n#include "IOS6LeoCall.h"\n#include "%s"\nstatic Modem calls_;' % (TEST + r'\modem_model.h').replace('\\', '/')),
                 ('static int mode = 2;', 'static void IOFree(void *p, size_t) { free(p); }\nstatic int mode = 2;'),
                 ('if (!strcmp(n, "leo_modem"))', 'if (!strcmp(n, "leo_call")) { *v = 2; return true; } if (!strcmp(n, "leo_modem"))'),
                 ('    ds.tx += "\\r\\n+CLIP:', '    if (scene != "call") ds.tx += "\\r\\n+CLIP:'),
                 ('else fail("the modem got', 'else if (scene == "call") { calls_.echo = false; calls_.time(clockNs / 1000000); calls_.command(c); } else fail("the modem got'),
                 ('    for (size_t n; (n = ds.rx.find', '    calls_.time(clockNs / 1000000); if (calls_.waitingBody) { calls_.bytes(ds.rx); ds.rx.clear(); } ds.tx += calls_.out; calls_.out.clear();\n    for (size_t n; !calls_.waitingBody && (n = ds.rx.find'),
                 ('int main(int c, char **v)', '#include "%s"\nint main(int c, char **v)' % (TEST + r'\glue_scenes.inc').replace('\\', '/')),
                 ('modem_register(); cell_register();', 'modem_register(); cell_register(); call_register();'),
                 ('    // what must be refused\n', '    if (name == "call") return call_scene();\n    // what must be refused\n')):
        assert t.count(a) == 1, a
        t = t.replace(a, b)
    with open(out + r'\cell_calls_test.cpp', 'w', encoding='utf-8') as f:
        f.write(t)
    cxx(out + r'\cell_calls_test.cpp', 'cell_calls_test.exe', '-DOSMemoryBarrier()=', '-idirafter', mine.A.rstrip('\\'))
    for scene in ('call absent ask normal packets slow short nooptions vj pap chap mschap nodns latedns mute noise impatient radio off0 '
                  'dead nosim pin roaming refuse nochannel badlogin silent noaddress').split():
        run('cell_calls_test.exe', scene)

if sys.argv[2:] != ['pc']:
    # the phone compile of W\cell\modem\check.py, on these files
    source = open(CELL + r'\modem\check.py', encoding='utf-8').read()
    block = source[source.index("if sys.argv[2:] != ['pc']:"):source.index('sys.exit(')].replace('[Cc]ell', '[Cc]ell|[Cc]all|[Vv]oice')
    space = dict(sys=sys, os=os, re=re, subprocess=subprocess, shlex=__import__('shlex'), apply=mine, out=out, failed=0)
    exec(block, space)
    if space['failed']:
        failed.append('phone compile')
sys.exit('FAILED: ' + ', '.join(failed) if failed else print('ALL OK'))
