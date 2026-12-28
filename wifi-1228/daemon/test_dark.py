"""test_dark.py [SRC]   leo_dark.h on the PC (rule, and real select on real pipes), then the changed files of the daemon and of leo-xtra through the
phone's compiler, syntax only. SRC = daemon-src, default cell\\data\\out\\daemon-work\\daemon-src; only read. Copies in dark-test\\, removed at the end."""
import os
import shutil
import subprocess
import sys

sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(H))
SRC = sys.argv[1] if len(sys.argv) > 1 else W + r'\cell\data\out\daemon-work\daemon-src'
G, T = r'E:\Tools\msys64\usr\bin', H + r'\dark-test'
C = r'''
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <signal.h>
typedef unsigned int leo_u32; typedef unsigned long long leo_u64; typedef unsigned long leo_size;
#define LEO_DARK_TEST
#define LEO_NONBLOCK 0x4000
#define sleep t_sleep
#define select t_select
static int t_sleep(unsigned); static int screen_is = 1;
static int leo_dark_lit(void) { return screen_is; }
#include "leo_dark.h"
#undef select
#undef sleep
extern unsigned sleep(unsigned); extern unsigned alarm(unsigned);
static int slept, tell[2], bad, all;
static int t_sleep(unsigned s) { slept += s; return 0; }
int t_select(int n, void *a, void *b, void *c, LeoDarkTime *t) { long real[2] = { t->sec, t->usec }; unsigned long long s[32] = { 0 }; memcpy(s, a, 128); int r = select(n, (fd_set *)s, b, c, (struct timeval *)real); memcpy(a, s, 128); return r; }
leo_u32 notify_register_file_descriptor(const char *n, int *fd, int f, int *t) { (void)n; (void)f; *t = 1; if (pipe(tell)) return 1; *fd = tell[0]; return 0; }
#define OK(text, x) do { ++all; if (!(x)) { ++bad; printf("BAD %s (line %d)\n", text, __LINE__); } } while (0)
static void on(int s) { (void)s; leo_dark_poke(); }
static double clock_(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
int main(void)
{
	struct leo_dark k = { 0, 0, 0, 0 };
	leo_u64 t = 1000;
	for (int i = 0; i < 5; ++i) OK("lit", leo_dark_wait(&k, t++, 1, 0, 0, 0, 1) == 1);
	for (int i = 0; i < 120; ++i) OK("two minutes as before", leo_dark_wait(&k, t++, 0, 0, 0, 1, 1) == 1);
	OK("a minute", leo_dark_wait(&k, t, 0, 0, 0, 1, 1) == 60);
	OK("joined: 5", leo_dark_wait(&k, t, 0, 0, 1, 1, 1) == 5);
	OK("a child runs: 1", leo_dark_wait(&k, t, 0, 1, 0, 1, 1) == 1);
	OK("lit again", leo_dark_wait(&k, t, 1, 0, 0, 2, 1) == 1 && leo_dark_wait(&k, t + 1, 1, 0, 0, 2, 1) == 1 && leo_dark_wait(&k, t + 2, 1, 0, 0, 2, 1) == 1);
	(void)leo_dark_wait(&k, t + 3, 0, 0, 0, 2, 1);
	OK("no message this time: every 5 s", leo_dark_wait(&k, t + 300, 0, 0, 0, 2, 1) == 5);
	memset(&k, 0, sizeof k);
	(void)leo_dark_wait(&k, 1, 1, 0, 0, 0, 1); (void)leo_dark_wait(&k, 2, 1, 0, 0, 1, 1);   /* message first, screen reads dark after it */
	(void)leo_dark_wait(&k, 3, 0, 0, 0, 1, 1);
	OK("message a moment early", leo_dark_wait(&k, 200, 0, 0, 0, 1, 1) == 60);
	OK("leo-xtra: never under its step", leo_dark_wait(&k, 200, 0, 0, 1, 1, 5) == 5 && leo_dark_wait(&k, 200, 0, 0, 0, 1, 5) == 60);

	leo_dark_begin();
	signal(SIGALRM, on);
	double b = clock_();
	OK("lit: sleep(1), no message", leo_dark_sleep(1, 1) == 0 && slept == 1 && clock_() - b < 0.5);
	(void)write(tell[1], "abcd", 4);
	OK("a message is counted", leo_dark_sleep(1, 1) == 1 && slept == 2);
	(void)write(tell[1], "abcd", 4); b = clock_();
	OK("a message from before the sleep ends it at once", leo_dark_sleep(60, 1) == 1 && clock_() - b < 0.5);
	leo_dark_poke(); b = clock_();
	OK("a signal from before the sleep too", leo_dark_sleep(60, 1) == 0 && clock_() - b < 0.5);
	alarm(1); b = clock_();
	OK("a signal during the sleep", leo_dark_sleep(60, 1) == 0 && clock_() - b < 1.7);
	b = clock_();
	OK("sleeps to the end, once", leo_dark_sleep(2, 1) == 0 && clock_() - b > 1.8 && clock_() - b < 2.6);
	for (int i = 0; i < 100000; ++i) leo_dark_poke();
	OK("many signals do not block", 1);
	printf("%d checks, %d failed\n", all, bad);
	return bad != 0;
}
'''
os.makedirs(T)
try:
    shutil.copy(H + r'\leo_dark.h', T)
    with open(T + r'\t.c', 'w', newline='\n') as f:
        f.write(C)
    env = dict(os.environ, PATH=G + os.pathsep + os.environ['PATH'])
    subprocess.run([G + r'\gcc.exe', '-O1', '-w', 't.c', '-o', 't.exe'], env=env, cwd=T, check=True, creationflags=0x40)
    r = subprocess.run([T + r'\t.exe'], env=env, timeout=60, creationflags=0x40).returncode
    sys.path.insert(0, W + r'\wifi-panel\tools')
    import build as wb
    for what, src in (('daemon', SRC), ('xtra', W + r'\gps\xtra\src')):
        d = T + '\\' + what
        shutil.copytree(src, d, ignore=shutil.ignore_patterns('*.o', '*.exe'))
        if what == 'xtra':
            for n in ('cf_abi.h', 'runtime_abi.h', 'leo_gps.h'):
                shutil.copy(W + r'\gps\xtra\out\src' + '\\' + n, d)
        subprocess.run([sys.executable, '-B', H + r'\dark.py', what, d, 'write'], check=True)
        for f in ('daemon.c', 'save.c', 'helpers.c', 'clock.c', 'wifi_auto.c') if what == 'daemon' else ('main.c',):
            q = subprocess.run([wb.LLVM / 'clang.exe', '-target', 'armv7-apple-ios6.0', '-mthumb', '-Os', '-Wall', '-Wextra', '-Werror', '-Wno-unused-command-line-argument', '-ffreestanding',
                                '-fno-builtin', '-std=gnu99', '-fsyntax-only', f], cwd=d, creationflags=0x40)
            print('ok' if not q.returncode else 'FAILED', what, f)
            r |= q.returncode
        subprocess.run([sys.executable, '-B', H + r'\dark.py', what, d, 'undo'], check=True)
finally:
    shutil.rmtree(T)
sys.exit(1 if r else 0)
