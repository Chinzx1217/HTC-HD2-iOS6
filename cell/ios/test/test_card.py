"""test_card.py IMAGE SCRATCH-DIR   card_cell.py on a copy of IMAGE (only read): check, write with undo file, "already installed", a second write
refused, the new files as they should be, undo, and the copy is byte for byte the old image. Deletes its copy and undo file at the end."""
import ctypes
import hashlib
import os
import shutil
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
IOS = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.path.dirname(os.path.dirname(IOS))
sys.path.insert(0, W + r'\wifi-panel\tools')
import hfs  # noqa: E402
image, scratch = sys.argv[1:]
os.makedirs(scratch, exist_ok=True)
copy, undo = scratch + r'\CELL-TEST.HFS', scratch + r'\cell-test-undo.bin'
assert not os.path.exists(copy) and not os.path.exists(undo)


def sha(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        while b := f.read(1 << 22):
            h.update(b)
    return h.hexdigest()


def run(want, *a, journal=False):
    env = {**os.environ, 'PYTHONIOENCODING': 'utf-8'}
    env.pop('HD2_UNDO', None)
    if journal:
        env['HD2_UNDO'] = undo
    r = subprocess.run([sys.executable, '-B', *a], env=env, capture_output=True, encoding='utf-8', errors='replace')
    text = (r.stdout + r.stderr).strip()
    assert want in text, text[-2000:]
    print(want, '|', text.splitlines()[-1][:200], flush=True)


tool = IOS + r'\card_cell.py'
try:
    shutil.copyfile(image, copy)
    before = sha(copy)
    run('PLAN OK', tool, copy)
    assert sha(copy) == before
    run('WRITTEN AND READ BACK OK', W + r'\out\b10_step.py', tool, copy, '--write', journal=True)     # its undo file also has the old free blocks
    run('already installed', tool, copy)
    v = hfs.Volume(copy)
    p = v.perms(v.lookup('/usr/sbin/leo-cell'))
    assert (p['uid'], p['gid'], p['mode'] & 0o7777) == (0, 0, 0o755), p
    with open(IOS + r'\out\leo-cell', 'rb') as f:
        assert v.read_file('/usr/sbin/leo-cell') == f.read()
    v.f.close()
    run('', W + r'\tools\undo.py', undo, copy, '--write')
    assert sha(copy) == before
    print('undo: the image is byte for byte as before')
finally:
    for p in (copy, undo):
        if os.path.exists(p):
            os.remove(p)
print('ALL OK')
