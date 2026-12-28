"""heavy.py WHAT -- SCRIPT ARGS [-- SCRIPT ARGS ...]   waits until no line in E:\\Tools\\HEAVY-JOB.txt begins with HD2 and the PC is calm, writes its own line there,
runs the Python scripts one after another at Idle, stops at the first error, and takes its line away again."""
import ctypes
import os
import subprocess
import sys
import time

FILE = r'E:\Tools\HEAVY-JOB.txt'
k = ctypes.windll.kernel32
k.SetPriorityClass(ctypes.c_void_p(-1), 0x40)


def load(seconds=6):
    def now():
        a = [ctypes.c_uint64() for _ in range(3)]
        k.GetSystemTimes(*map(ctypes.byref, a))
        return [x.value for x in a]
    a = now()
    time.sleep(seconds)
    b = [y - x for x, y in zip(a, now())]
    return 100 - 100 * b[0] / max(1, b[1] + b[2])


def lines():
    try:
        with open(FILE, encoding='utf-8', errors='replace') as f:
            return f.read().splitlines()
    except FileNotFoundError:
        return []


def free_mb():
    class M(ctypes.Structure):
        _fields_ = [('n', ctypes.c_uint32), ('load', ctypes.c_uint32)] + [(x, ctypes.c_uint64) for x in 'abcdefg']
    m = M(ctypes.sizeof(M))
    k.GlobalMemoryStatusEx(ctypes.byref(m))
    return m.b >> 20


def others():
    """HD2 lines in the way: for a short compile an emulator is not"""
    return [x for x in lines() if x.startswith('HD2') and x != line and (big or 'emulator' not in x)]


what, *rest = ' '.join(sys.argv[1:]).split(' -- ')
end = time.time() + 5 * 3600
line = 'HD2, wifi: %s (Idle), pid %d, %s' % (what, os.getpid(), time.strftime('%d %b %H:%M'))
big = 'emulator' in what
if not big:
    k.SetProcessAffinityMask(ctypes.c_void_p(-1), ctypes.c_size_t(4))        # one core
while True:
    if time.time() > end:
        sys.exit('waited five hours')
    if others() or free_mb() < 4096 or (big and load() > 85):
        time.sleep(15)
        continue
    old = lines()
    with open(FILE, 'a', encoding='utf-8') as f:
        f.write(line + '\n')
    time.sleep(1)
    if not others():
        break
    keep = [x for x in lines() if x != line]                # somebody was faster
    with open(FILE, 'w', encoding='utf-8') as f:
        f.write('\n'.join(keep) + '\n')
print(time.strftime('%H:%M:%S'), 'my turn', flush=True)
try:
    for job in rest:
        r = subprocess.run([sys.executable, '-B', *job.split()], creationflags=0x40)
        print(time.strftime('%H:%M:%S'), job, 'ended with', r.returncode, flush=True)
        if r.returncode:
            sys.exit(1)
finally:
    keep = [x for x in lines() if x != line and x.strip()]
    if keep:
        with open(FILE, 'w', encoding='utf-8') as f:
            f.write('\n'.join(keep) + '\n')
    elif os.path.exists(FILE):
        os.remove(FILE)
