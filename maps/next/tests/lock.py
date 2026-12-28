"""lock.py take | free | who      out\\EMU6.lock for the map tests. take: only if it is not there and at most four emulators run"""
import os
import subprocess
import sys
import time

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
LOCK = W + r'\out\EMU6.lock'
r = subprocess.run(['powershell', '-NoProfile', '-Command', "Get-CimInstance Win32_Process -Filter \"Name like 'qemu%'\" | % { \"$($_.ProcessId) $($_.CommandLine)\" }"], capture_output=True, text=True, errors='replace')
run = [x for x in r.stdout.splitlines() if x.strip()]
for x in run:
    print(x.split()[0], [w for w in x.replace('"', '').split() if 'run-' in w or 'zImage' in w or ':44' in w][:4])
if sys.argv[1] == 'take':
    if len(run) > 4:
        sys.exit('five are running already')
    with open(LOCK, 'x') as f:                              # fails if somebody has it
        f.write('maps: slot 6, Maps 1.1, by order of main, from %s, the other part\n' % time.strftime('%H:%M (%d %b)'))
    print('taken')
elif sys.argv[1] == 'free':
    assert open(LOCK).read().startswith('maps:'), 'not ours'
    os.remove(LOCK)
    print('free again')
