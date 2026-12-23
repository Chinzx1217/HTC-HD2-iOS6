"""flickprof.py N x0 y0 x1 y1 MS [SECONDS]   swipe on emulator N, then sample the CPU after the lift.
Prints when the picture changed and where the CPU was in between (kernel and shared cache names)."""
import bisect
import collections
import os
import re
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
args, sys.argv = sys.argv[1:], sys.argv[:1]
sys.path[:0] = [HERE, os.path.join(HERE, '..', 'qemu')]
import hd2  # noqa: E402
import cachesym as cs  # noqa: E402
from sb_relink import kernel_symbols  # noqa: E402

n, x0, y0, x1, y1, ms = (int(v) for v in args[:6])
secs = float(args[6]) if len(args) > 6 else 2.5
ks = sorted((v & ~1, k) for k, v in kernel_symbols(os.path.join(HERE, '..', 'out', 'mach_kernel.sys')).items())
kv = [k[0] for k in ks]
import subprocess
o = subprocess.run([sys.executable, os.path.join(HERE, '..', 'qemu', 'serial-cmd.py'), '--port', str(5560 + n), '--wait', '3', 'stack 23'],
                   capture_output=True).stdout.decode('utf-8', 'replace')
m = re.search(r'main-base=(\w+) cache-slide=(\w+)', o)
slide = int(m[2], 16) if m else 0
q = hd2.Qmp(4450 + n)
tmp = os.path.join(HERE, '..', 'out', 'flickprof.ppm').replace('\\', '/')
q._move(x0, y0)
q.event('btn', button='left', down=True)
steps, begin = max(3, ms // 8), time.time()
for i in range(1, steps + 1):
    q._move(x0 + (x1 - x0) * i / steps, y0 + (y1 - y0) * i / steps)
    time.sleep(max(0, begin + i * ms / 1000 / steps - time.time()))
q.event('btn', button='left', down=False)
up, last, rows = time.time(), None, []
while time.time() < up + secs:
    t = time.time() - up
    r = q.hmp('info registers')
    pc, lr = int(re.search(r'R15=(\w+)', r)[1], 16), int(re.search(r'R14=(\w+)', r)[1], 16)
    change = False
    if len(rows) % 4 == 0:
        q.cmd('screendump', filename=tmp)
        raw = open(tmp, 'rb').read()[480 * 3 * 50:]
        change, last = last is not None and raw != last, raw
    rows.append((t, pc, lr, change))
os.unlink(tmp)
spans, cache = [], {}
for va, name in cs.images:
    x = cs.info(va)[1]
    spans.append((x[0], x[0] + x[1], va, name.split('/')[-1]))


def sym(a):
    if a >= 0x80000000:
        i = bisect.bisect_right(kv, a & ~1) - 1
        return 'K:' + ks[i][1] if i >= 0 else 'K:%x' % a
    u = (a - slide) & ~1
    for lo, hi, va, name in spans:
        if lo <= u < hi:
            if va not in cache:
                cache[va] = cs.symbols(va)
            s = cache[va]
            i = bisect.bisect_right(s, (u, '~~')) - 1
            return '%s`%s' % (name, s[i][1] if i >= 0 else '?')
    return 'app:%x' % (a & ~0xfff)


part, start = collections.Counter(), 0.0
for t, pc, lr, change in rows + [(secs, 0, 0, True)]:
    if change:
        tot = sum(part.values())
        print('%4d..%4d ms, %d samples, then the picture changed' % (start * 1000, t * 1000, tot))
        for (a, b), k in part.most_common(9):
            print('     %3d%%  %s  <- %s' % (100 * k / tot, a, b))
        part, start = collections.Counter(), t
    if pc:
        part[(sym(pc), sym(lr))] += 1
