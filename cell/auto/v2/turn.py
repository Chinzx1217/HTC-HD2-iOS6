"""turn.py WHAT -- SCRIPT [ARG ...] [-- SCRIPT ...]   runs Python scripts one after another at Idle on one core, under an own line in E:\\Tools\\HEAVY-JOB.txt.
Waits while another compile or build has a line or less than 4 GB of memory are free, also an emulator (28 Dec)."""
import ctypes
import os
import re
import subprocess
import sys
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
import heavy_line

FILE = r'E:\Tools\HEAVY-JOB.txt'
LOCK = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'out', 'BUILD.lock')      # a kernel build; make_sim.py would refuse
k = ctypes.WinDLL('kernel32', use_last_error=True)
k.OpenProcess.restype = ctypes.c_void_p
k.OpenProcess.argtypes = [ctypes.c_uint32, ctypes.c_int, ctypes.c_uint32]
k.WaitForSingleObject.argtypes = [ctypes.c_void_p, ctypes.c_uint32]
k.CloseHandle.argtypes = [ctypes.c_void_p]
k.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
k.SetProcessAffinityMask(ctypes.c_void_p(-1), ctypes.c_size_t(0x8))


def alive(pid):
    h = k.OpenProcess(0x100000, 0, pid)
    if not h:
        return ctypes.get_last_error() == 5
    r = k.WaitForSingleObject(h, 0) == 0x102
    k.CloseHandle(h)
    return r


def lines():
    try:
        with open(FILE, encoding='utf-8', errors='replace') as f:
            return [x for x in f.read().splitlines() if x.strip()]
    except OSError:
        return []


def others():
    r = []
    for x in lines():
        p = re.search(r'pid\s*(\d+)', x)
        if p and p.group(1) == os.environ.get('HD2_BESIDE'):        # only when the coordinator allows this one job beside that one
            continue
        if x != mine and (not p or alive(int(p.group(1)))):
            r.append(x)
    return r


class Memory(ctypes.Structure):
    _fields_ = [('size', ctypes.c_uint32), ('load', ctypes.c_uint32)] + [(x, ctypes.c_uint64) for x in 'a free c d e f g'.split()]


def memory():
    m = Memory()
    m.size = ctypes.sizeof(m)
    k.GlobalMemoryStatusEx(ctypes.byref(m))
    return m.free / 2 ** 30


def running():          # only another HD2 compile holds up a short one: one HD2 and one 3DX+ job may run side by side (BRIEF-1228.md, "Sharing with 3DX+")
    first = os.environ.get('HD2_AFTER')                                  # a pattern: jobs that go before this one also while they still wait
    r = [x for x in others() if not x.upper().startswith(('WAITING', '3DX+')) or first and re.match('WAITING HD2', x) and re.search(first, x)]
    return r + (['out\\BUILD.lock'] if os.path.exists(LOCK) else [])


def free():
    return not running()


what, *jobs = ' '.join('"%s"' % a if ' ' in a else a for a in sys.argv[1:]).split(' -- ')
mine = 'HD2 sim, %s (pid %d, Idle, 1 core), %s' % (what.strip('"'), os.getpid(), time.strftime('%H:%M'))
waiting = 'WAITING ' + mine


def put(line=None):                                     # this program's one line: waiting, running or none; under the lock of tools\\heavy_line.py, the lines of others stay
    heavy_line.change(lambda l: [x for x in l if x.decode('utf-8', 'replace') not in (mine, waiting)] + ([line.encode()] if line else []))


while True:
    put(waiting)
    while not free() or memory() < float(os.environ.get('HD2_GB', '4')):          # less than 4 only when the coordinator says so
        print(time.strftime('%H:%M:%S'), 'waits: %.1f GB free;' % memory(), '; '.join(running()), flush=True)
        time.sleep(10)
    put(mine)
    time.sleep(3)
    if free():
        break
    put(waiting)                                        # two at once: this one steps back
    time.sleep(5 + os.getpid() % 9)
print(time.strftime('%H:%M:%S'), 'my turn', flush=True)
code = 0
try:
    for job in jobs:
        args = [a or b for a, b in re.findall(r'"([^"]*)"|(\S+)', job)]
        child = subprocess.Popen([sys.executable, '-X', 'utf8', '-B', *args], creationflags=0x40)
        low = 0                                              # seconds in a row below the limit; HD2_FOR: so many are allowed (the coordinator, 28 Dec: 1.2 GB, 20 s)
        while child.poll() is None:
            time.sleep(1)
            low = low + 1 if memory() < float(os.environ.get('HD2_STOP', '2')) else 0
            if low > int(os.environ.get('HD2_FOR', '0')):                       # only this child and what it started
                print('less than %s GB free: stopped' % os.environ.get('HD2_STOP', '2'), flush=True)
                subprocess.run(['taskkill', '/F', '/T', '/PID', str(child.pid)], capture_output=True)
                child.wait()
        code = child.returncode
        print(time.strftime('%H:%M:%S'), os.path.basename(args[0]), 'ended with', code, flush=True)
        if code:
            break
finally:
    put()
sys.exit(code)
