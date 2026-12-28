"""turn.py hold DIR "WHAT"   own line in E:\\Tools\\HEAVY-JOB.txt; makes DIR\\turn when every earlier line that begins with HD2 is gone (its process ended or the line
                         taken away); takes its own line away and ends when DIR\\done appears.      turn.py wait DIR   ends when DIR\\turn is there
Reads and adds only; the lines of others stay as they are."""
import ctypes
import os
import re
import sys
import time

FILE = r'E:\Tools\HEAVY-JOB.txt'
k = ctypes.windll.kernel32
k.SetPriorityClass(ctypes.c_void_p(-1), 0x40)


def alive(pid):
    h = k.OpenProcess(0x1000, False, pid)
    if not h:
        return False
    code = ctypes.c_ulong()
    k.GetExitCodeProcess(h, ctypes.byref(code))
    k.CloseHandle(h)
    return code.value == 259


def lines():
    with open(FILE, 'rb') as f:
        return f.read().splitlines(True)


what, d = sys.argv[1], sys.argv[2]
if what == 'wait':
    while not os.path.exists(d + r'\turn'):
        time.sleep(5)
    sys.exit(print('my turn', time.strftime('%H:%M')))
mine = ('HD2, web: %s, pid %d, 28 Dec %s' % (sys.argv[3], os.getpid(), time.strftime('%H:%M'))).encode()
old = lines()
with open(FILE, 'ab') as f:
    f.write((b'' if not old or old[-1].endswith(b'\n') else b'\r\n') + mine + b'\r\n')
while not os.path.exists(d + r'\done'):
    if not os.path.exists(d + r'\turn'):
        before = []
        for x in lines():
            if x.strip() == mine:
                break
            m = re.search(rb'pid (\d+)', x)
            if re.match(rb'(?:WAITING )?HD2\b', x) and m and alive(int(m[1])):
                before.append(x)
        if not before:
            open(d + r'\turn', 'w').close()
    time.sleep(10)
rest = [x for x in lines() if x.strip() != mine]
with open(FILE, 'wb') as f:
    f.writelines(rest)
