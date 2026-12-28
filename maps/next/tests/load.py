"""load.py [SECONDS]     who uses the processor of this PC (only looks), and the guest's clock of slot 6"""
import os
import re
import subprocess
import sys
import time

S = float(sys.argv[1]) if len(sys.argv) > 1 else 8


def look():
    r = subprocess.run(['powershell', '-NoProfile', '-Command', "Get-Process | % { \"$($_.Id)|$($_.ProcessName)|$($_.CPU)|$($_.PriorityClass)\" }"], capture_output=True, text=True)
    return {x.split('|')[0]: x.split('|')[1:] for x in r.stdout.splitlines() if x.count('|') == 3}


a, t = look(), time.time()
time.sleep(S)
b, t = look(), time.time() - t
rows = sorted(((float(b[p][1] or 0) - float(a[p][1] or 0)) / t, p, *b[p][::2]) for p in b if p in a)[::-1]
print(os.cpu_count(), 'cores')
for r in rows[:14]:
    print('%5.2f cores  %6s %-24s %s' % r)
W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
stamps = re.findall(r'timestamp=(\d+)', open(W + r'\qemu\run-6\usb-serial.log', encoding='latin-1').read())
print('last touch at guest second', int(stamps[-1]) / 1e9 if stamps else None)
