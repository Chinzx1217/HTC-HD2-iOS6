"""check.py NEW-SCRATCH-DIR   undo round trip, phone compile of the three changed files, PC test of the real motor code with
IOS6LeoKeyVib.h, and of the back-key switch in kern_exec.c. Writes only into SCRATCH-DIR (must not exist). Idle priority."""
import ctypes
import os
import re
import shlex
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.windll.kernel32.GetCurrentProcess(), 0x40)
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
W, out = os.path.dirname(HERE), os.path.abspath(sys.argv[1])
os.makedirs(out)                                    # never somebody else's folder
sys.path.insert(0, HERE)
import apply  # noqa: E402

texts = apply.build()
for path, old, new in reversed(apply.EDITS):
    eol = b'\r\n' if texts[path].count(b'\r\n') * 2 > texts[path].count(b'\n') else b'\n'
    a, b = (x.encode().replace(b'\n', eol) for x in (new, old))
    assert texts[path].count(a) == 1, (path, old[:60])
    texts[path] = texts[path].replace(a, b)
assert all(open(p, 'rb').read() == t for p, t in texts.items())
print('undo round trip: OK')
subprocess.run([sys.executable, '-B', HERE + r'\apply.py', 'out', out], check=True)

# the compile commands of hd2-settings\\check.py, for these files
source = open(W + r'\hd2-settings\check.py', encoding='utf-8').read()
part = source[source.index("defs = 'KERNEL"):source.index("sys.exit('FAILED'")]
names = ('IOS6LeoAlerts.cpp', 'IOS6LeoUSBSerial.cpp', 'kern_exec.c')
part = re.sub(r"for name in sys.argv.*?:\n", lambda m: 'for name in %r:\n' % (names,), part, count=1)
part = part.replace("'hd2|Hd2|HD2|early|volume|_switch|Seconds'", "'KeyVib|keyvib|kv[A-Z]|leo_back'")
X = W + r'\xnu-hd2\xnu'
env = dict(os=os, re=re, shlex=shlex, subprocess=subprocess, sys=sys, X=X, out=out, A=apply.A.rstrip('\\'),
           R=X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO', E=X + r'\BUILD\obj\EXPORT_HDRS', CLANG=re.search(r"CLANG = r'(.*?)'", source).group(1))
exec(part, env)

pc = out + r'\pc'
os.makedirs(pc)
t = open(out + r'\IOS6LeoAlerts.cpp', encoding='latin1').read().replace('\r\n', '\n')
cut = t[t.index('static bool vibBoot;'):t.index('static bool motorReady(void){')]
cut, n = re.subn(r'__asm__ __volatile__\([^;]*;', '', cut)
assert n == 1
open(pc + r'\motor.inc', 'w', newline='\n').write(cut)
e = open(out + r'\kern_exec.c', encoding='latin1').read().replace('\r\n', '\n')


def func(start):
    a = e.index(start)
    return e[a:e.index('\n}\n', a) + 3] + '\n'


# the real switch, crash guard and "load" of kern_exec.c around stand-ins
open(pc + r'\back.inc', 'w', newline='\n').write(func('static int\nleo_back_load(void)') + func('unsigned\nios6leo_back_switch(int value)') + func('void\nleo_back_exit(pid_t pid, int status)'))
open(pc + r'\back.c', 'w', newline='\n').write(r'''
#include <stdio.h>
#include <signal.h>
#define SIGKILL 9
#define SIGBUS 10
#define SIGTRAP 5
#define SIGSYS 12
#define WIFSIGNALED(s) ((s)&127)
#define WTERMSIG(s) ((s)&127)
#define LEO_BACK_SLOTS 8
typedef int pid;
#define pid_t pid
struct timeval { long tv_sec, tv_usec; };
static long clock_s = 100;
static void microuptime(struct timeval *t) { t->tv_sec = clock_s; }
static int PE_parse_boot_argn(const char *n, int *v, int s) { *v = 1; return 1; }
static void leo_search_exit(pid_t p, int s) { }
int leo_back_key = 1; static int leo_back_quiet; static unsigned leo_back_deaths, level;
static struct { pid_t pid; long started; } leo_back_run[8];
static unsigned ios6leo_keyvib_level(void) { return level; }
#include "back.inc"
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); bad = 1; } } while (0)
int main(void)
{
	int bad = 0;
	CHECK(leo_back_load());
	CHECK(ios6leo_back_switch(0) == 1 && !leo_back_load());	/* off, no key vibration: as before */
	level = 2; CHECK(leo_back_load() && leo_back_key == 0 && ios6leo_back_switch(-1) == 1);
	CHECK(ios6leo_back_switch(0) == 1 && leo_back_load());	/* the page writes the same again */
	leo_back_run[0].pid = 5; leo_back_run[0].started = clock_s; leo_back_exit(5, SIGSEGV);
	CHECK(!leo_back_load() && leo_back_key == 0);			/* crash: off, also for key vibration */
	CHECK(ios6leo_back_switch(0) == 1 && !leo_back_load());	/* still off */
	CHECK(ios6leo_back_switch(1) == 3 && leo_back_load());
	leo_back_run[0].pid = 6; leo_back_run[0].started = clock_s; leo_back_exit(6, SIGSEGV);
	CHECK(!leo_back_load() && ios6leo_back_switch(-1) == 1);
	leo_back_key = -1; leo_back_quiet = 0; ios6leo_back_switch(0); CHECK(leo_back_load());	/* switched off before the first app */
	printf(bad ? "back switch: FAILED\n" : "back switch: OK\n");
	return bad;
}
''')
GXX = r'E:\Tools\msys64\ucrt64\bin\g++.exe'
path = dict(os.environ, PATH=os.path.dirname(GXX) + os.pathsep + os.environ['PATH'])
subprocess.run([GXX, '-std=c++17', '-Wall', '-Wno-misleading-indentation', '-Wno-unused', '-static', '-I' + pc, '-iquote', HERE + r'\kernel',
                HERE + r'\test.cpp', '-o', pc + r'\test.exe'], env=path, check=True)
subprocess.run([GXX.replace('g++', 'gcc'), '-w', '-static', '-I' + pc, pc + r'\back.c', '-o', pc + r'\back.exe'], env=path, check=True)
bad = env['failed'] | subprocess.run([pc + r'\test.exe'], env=path).returncode | subprocess.run([pc + r'\back.exe'], env=path).returncode
sys.exit('FAILED' if bad else print('ALL OK'))
