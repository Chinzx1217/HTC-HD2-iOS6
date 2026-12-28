"""same_test.py   the pic_small of next11 (the same as next10) against the one of next: same state and picture -> every point the same, for all colour orders and both turns.
Then picture_test.c, and the time of both on this PC (only their relation says something)."""
import os, re, shutil, subprocess, tempfile
N = os.path.dirname(os.path.abspath(__file__)); C = os.path.dirname(N)
G = r'E:\Tools\msys64\ucrt64\bin\gcc.exe'; env = dict(os.environ, PATH=os.path.dirname(G) + os.pathsep + os.environ['PATH'])
T = r'''#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "picture.h"
void old_small(struct pic_state *, const uint8_t *, uint32_t *);
static uint32_t rawW[HD2CAM_BYTES / 4], a[PIC_SMALL_W * PIC_SMALL_H + 1], b[PIC_SMALL_W * PIC_SMALL_H + 1];
int main(void) { struct pic_state s, o; pic_begin(&s); srand(5); a[PIC_SMALL_W * PIC_SMALL_H] = b[PIC_SMALL_W * PIC_SMALL_H] = 7;
 for (int n = 0; n < 60; n++) { uint32_t m = 0x3fffffffu >> n % 4; for (unsigned i = 0; i < HD2CAM_BYTES / 4; i++) rawW[i] = ((uint32_t)rand() << 17 ^ (uint32_t)rand() << 4 ^ (uint32_t)rand()) & (n % 3 ? m : ~0u);
  o = s; old_small(&o, (uint8_t *)rawW, a); pic_small(&s, (uint8_t *)rawW, b); if (memcmp(a, b, sizeof a)) { printf("DIFFERENT in %d\n", n); return 1; }
  if (abs((int)o.red - (int)s.red) > 30 || abs((int)o.blue - (int)s.blue) > 30 || abs((int)o.black - (int)s.black) > 2 || abs((int)o.mean - (int)s.mean) > 8) { printf("measured differently in %d: %u %u, %u %u, %u %u, %u %u\n", n, o.red, s.red, o.blue, s.blue, o.black, s.black, o.mean, s.mean); return 1; } }
 clock_t t = clock(); for (int i = 0; i < 400; i++) old_small(&o, (uint8_t *)rawW, a); double x = clock() - t; t = clock(); for (int i = 0; i < 400; i++) pic_small(&s, (uint8_t *)rawW, b); double y = clock() - t;
 printf("same; time old %.2f ms, new %.2f ms\n", x / 400 * 1000 / CLOCKS_PER_SEC, y / 400 * 1000 / CLOCKS_PER_SEC); return 0; }
'''
d = tempfile.mkdtemp(prefix='hd2cam')
def run(*c):
    r = subprocess.run(c, env=env, capture_output=True, text=True, creationflags=0x40)
    print((r.stdout + r.stderr).strip()[-600:])
    if r.returncode: raise SystemExit('FAILED')
try:
    for order in range(4):
        for turn in (1, 3):
            h = open(N + r'\app\picture.h', encoding='utf-8').read()
            h = re.sub(r'PIC_ORDER = 0 ', 'PIC_ORDER = %d ' % order, h); h = re.sub(r'PIC_TURN = 1 ', 'PIC_TURN = %d ' % turn, h)
            assert 'PIC_ORDER = %d ' % order in h and 'PIC_TURN = %d ' % turn in h
            open(d + r'\picture.h', 'w', encoding='utf-8').write(h)
            shutil.copy(N + r'\app\picture.c', d + r'\new.c'); shutil.copy(C + r'\next\app\picture.c', d + r'\old.c'); open(d + r'\t.c', 'w').write(T)
            i = ['-I', d, '-I', N + r'\kernel']
            run(G, '-O2', '-std=gnu99', '-Wall', '-Wextra', '-Werror', '-Wno-sign-compare', *i, '-c', d + r'\new.c', '-o', d + r'\new.o')
            run(G, '-O2', '-std=gnu99', *i, '-Dpic_small=old_small', '-Dpic_begin=o1', '-Dpic_full=o2', '-Dpic_exposure=o3', '-c', d + r'\old.c', '-o', d + r'\old.o')
            run(G, '-O2', '-std=gnu99', '-w', *i, d + r'\t.c', d + r'\new.o', d + r'\old.o', '-lm', '-o', d + r'\t.exe')
            print('order', order, 'turn', turn, end=': '); run(d + r'\t.exe')
            run(G, '-O2', '-std=gnu99', '-w', *i, N + r'\picture_test.c', d + r'\new.o', '-lm', '-o', d + r'\p.exe'); run(d + r'\p.exe')
finally:
    shutil.rmtree(d)