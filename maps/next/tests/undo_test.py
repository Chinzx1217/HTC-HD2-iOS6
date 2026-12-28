"""undo_test.py IMAGE SCRATCH-DIR     on a copy of IMAGE (only read): 1.0 as on the phone (maps\\tools), then 1.1 over it, once more, then undo: 1.0 again byte for byte?"""
import ctypes
import hashlib
import os
import shutil
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
image, scratch = sys.argv[1:]
os.makedirs(scratch, exist_ok=True)
copy, log = scratch + r'\MAPS-TEST.HFS', scratch + r'\undo-app.bin'
for p in (copy, log):
    assert not os.path.exists(p), p


def sha(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        while b := f.read(1 << 22):
            h.update(b)
    return h.hexdigest()


def run(*a, log=None):
    env = {k: v for k, v in os.environ.items() if k not in ('HD2_UNDO', 'HD2_MAPS_TEST')}
    if log:
        env['HD2_UNDO'] = log
    r = subprocess.run([sys.executable, '-B', *a], env=env, capture_output=True, text=True, creationflags=0x40)
    print(os.path.relpath(a[0], W), '|', ' | '.join(x for x in (r.stdout + r.stderr).strip().splitlines() if x.startswith(('new contents', 'PLAN', 'WRITTEN', 'STOP', 'Asser')))[:600])
    assert not r.returncode, (r.stdout + r.stderr)[-1500:]


try:
    shutil.copyfile(image, copy)
    run(W + r'\maps\tools\card_app.py', copy, '--write')
    run(W + r'\maps\tools\hide_apple.py', copy, '--write')
    before = sha(copy)
    run(W + r'\maps\next\tools\card_app.py', copy, '--write', log=log)
    assert sha(copy) != before
    run(W + r'\maps\next\tools\card_app.py', copy)
    run(W + r'\tools\undo.py', log, copy, '--write')
    print('SAME BYTES AS WITH 1.0' if sha(copy) == before else 'DIFFERENT')
finally:
    for p in (copy, log):
        if os.path.exists(p):
            os.remove(p)
