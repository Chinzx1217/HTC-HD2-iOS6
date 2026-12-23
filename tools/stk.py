"""stk.py SERIALPORT PROCNAME [frames] : symbolicated stackshot of a running process.
Shared cache frames get names; others are printed as main+offset."""
import bisect
import os
import re
import subprocess
import sys

sys.argv, args = [sys.argv[0]], sys.argv[1:]
import cachesym as cs

here = os.path.dirname(os.path.abspath(__file__))


def serial(cmd):
    r = subprocess.run([sys.executable, os.path.join(here, '..', 'qemu', 'serial-cmd.py'), '--port', args[0], '--wait', '6', cmd],
                       capture_output=True)
    return r.stdout.decode('utf-8', 'replace')


pid = args[1]
if not pid.isdigit():
    pid = re.findall(r'^\s*(\d+)\s+\d+ %s\s*$' % re.escape(args[1]), serial('ps'), re.M)[-1]
out = serial('stack ' + pid)
head = re.search(r'main-base=(\w+) cache-slide=(\w+)', out)
base, slide = int(head[1], 16), int(head[2], 16)
spans, cache = [], {}
for va, name in cs.images:
    t = cs.info(va)[1]
    spans.append((t[0], t[0] + t[1], va, name.split('/')[-1]))


def sym(a):
    u = (a - slide) & ~1
    for lo, hi, va, name in spans:
        if lo <= u < hi:
            if va not in cache:
                cache[va] = cs.symbols(va)
            s = cache[va]
            i = bisect.bisect_right(s, (u, '~~')) - 1
            return '%s`%s+0x%x' % (name, s[i][1], u - s[i][0]) if i >= 0 else name
    return 'main+0x%x' % (a - base) if base <= a < base + 0x400000 else '%x' % a


print('pid', pid, head[0])
for m in re.finditer(r'tid=(\w+) st=(\w+) wev=(\w+) pc=(\w+) lr=(\w+).*? r0=(\w+) r1=(\w+) r2=(\w+) r3=(\w+) r12=(\w+) bt=([\w,]+)', out):
    fr = [m[4], m[5]] + m[11].split(',')
    print('T%s st=%s wev=%s r0=%s r2=%s r3=%s' % (m[1], m[2], m[3], m[6], m[8], m[9]))
    for x in fr[:int(args[2]) if len(args) > 2 else 40]:
        print('    ' + sym(int(x, 16)))
