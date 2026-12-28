"""patient.py [STEP ...]   hand.py attach until the phone is unlocked, then the steps of hand.py do; goes on when a busy PC lets QMP time out"""
import os
import subprocess
import sys
import time

H = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'hand.py')
end = time.time() + 4 * 3600


def tries(words):
    while time.time() < end:
        r = subprocess.run([sys.executable, '-B', H] + words, capture_output=True, text=True, errors='replace')
        text = (r.stdout + r.stderr).strip()
        print(time.strftime('%H:%M:%S'), words[:2], r.returncode, text[-300:] if r.returncode and 'Timeout' not in text else text.splitlines()[-1:] if r.returncode else text, flush=True)
        if not r.returncode:
            return
        time.sleep(20)
    sys.exit('gave up')


if '--in' not in sys.argv:
    tries(['attach'])
for s in sys.argv[1:]:
    if s != '--in':
        tries(['do', s])
