"""prof.py SECONDS OUT.json [HZ [TAP-X TAP-Y]]   samples the running emulator 5: program, thread, place in the code. Guest time counts instructions (1 ns each), the
samples are taken by guest time, so the shares are shares of processor work, not of the PC's time. Reads only.
prof.py show OUT.json [KERNEL-SYMBOL-FILE] [FROM TO]    the shares (guest seconds)"""
import collections
import json
import os
import re
import struct
import subprocess
import sys
import time

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.dont_write_bytecode = True
sys.path[:0] = ['X:/qemu', W + r'\wifi-panel\tools']
KERNEL = W + r'\b3\mach_kernel-B14ze.sys'
NM = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\llvm-nm.exe'


def symbols(path):
    out = []
    for x in subprocess.run([NM, path], capture_output=True, text=True).stdout.splitlines():
        p = x.split()
        if len(p) == 3 and p[1] in 'tTsSdDbB':
            out.append((int(p[0], 16), p[2]))
    return sorted(out)


def sample(seconds, out, hz, tap=None):
    import hd2
    q = hd2.Qmp(4455)
    if tap:                                             # the monitor has one place: the touch comes from here
        q.tap(int(tap[0]), int(tap[1]), 200)
    sym = {n: a for a, n in symbols(KERNEL)}
    cur = sym['_CurrentThread']

    def words(a, n):
        t = q.hmp('x /%dxw 0x%x' % (n, a))
        return [int(x, 16) for x in re.findall(r'0x([0-9a-f]{8})', t)]
    rows, end, names = [], time.time() + seconds, {}
    while time.time() < end:
        q.cmd('stop')
        r = q.hmp('info registers')
        pc = int(re.search(r'R15=([0-9a-f]+)', r).group(1), 16)
        lr = int(re.search(r'R14=([0-9a-f]+)', r).group(1), 16)
        psr = int(re.search(r'PSR=([0-9a-f]+)', r).group(1), 16)
        # another mode (user) sees no kernel memory of other rights through x: qemu's debug read ignores rights
        th = (words(cur, 1) or [0])[0]
        name, pid = '?', -1
        if th:
            task = (words(th + 928, 1) or [0])[0]
            bsd = (words(task + 512, 1) or [0])[0] if task else 0
            if bsd:
                if bsd not in names:
                    w = words(bsd + 8, 1)
                    s = struct.pack('<4I', *(words(bsd + 396, 4) + [0] * 4)[:4])
                    names[bsd] = (s.split(b'\0')[0].decode('latin-1'), w[0] if w else -1)
                name, pid = names[bsd]
        q.cmd('cont')
        t = q.hmp('info icount') if len(rows) % 20 == 0 else ''
        rows.append((round(time.time(), 3), pc, lr, psr & 31, name, pid, th, t[:200]))
        time.sleep(max(0, 1 / hz - .002))
        if len(rows) % 200 == 0:
            names.clear()
    json.dump(rows, open(out, 'w'))
    print(len(rows), 'samples')


def place():
    import build as wb
    index = json.loads(__import__('gzip').open(wb.INDEX).read())
    return index


def show(path, kernel):
    rows = json.load(open(path))
    ks = symbols(kernel)
    import bisect
    ka = [a for a, _ in ks]
    who, what, idle = collections.Counter(), collections.defaultdict(collections.Counter), 0
    for t, pc, lr, mode, name, pid, th, _ in rows:
        if pc >= 0x80000000:
            i = bisect.bisect(ka, pc) - 1
            f = 'K ' + ks[i][1]
        else:
            f = 'U %08x' % (pc & ~0xfff)
        who[name, mode != 16] += 1
        what[name][f] += 1
    n = len(rows)
    for (a, k), c in who.most_common(16):
        print('%5.1f%%  %-18s %s' % (100 * c / n, a, 'kernel' if k else 'user'))
    for a in [x for x, _ in collections.Counter({k: sum(v.values()) for k, v in what.items()}).most_common(5)]:
        print('--', a)
        for f, c in what[a].most_common(22):
            print('   %5.1f%%  %s' % (100 * c / n, f))


if __name__ == '__main__':
    if sys.argv[1] == 'show':
        show(sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else KERNEL)
    else:
        sample(float(sys.argv[1]), sys.argv[2], float(sys.argv[3]) if len(sys.argv) > 3 else 25, sys.argv[4:6])
