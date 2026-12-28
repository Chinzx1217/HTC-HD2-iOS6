"""rehearse.py STEP.py ...   the card steps one after the other with the real into_storage.py on a copy of release-pack\\ref: plan, write, again;
then every one undone, newest first, and HD2DATA.BIN compared byte for byte. The copy is deleted at the end"""
import ctypes
import hashlib
import os
import shutil
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
D = r'D:/scratch\emu-apps\card'       # 2.1 GB, deleted at the end
I = D + r'\ios6'
into = W + r'\cell\calls\card\into_storage.py'
good = True


def py(*a, undo='', need=''):
    global good
    r = subprocess.run([sys.executable, '-B', *a], capture_output=True, text=True, encoding='utf-8', errors='replace', env={**os.environ, 'HD2_UNDO': undo, 'PYTHONUTF8': '1'})
    t = (r.stdout + r.stderr).strip()
    ok = r.returncode == 0 and need in t
    good &= ok
    print('OK   ' if ok else 'WRONG', os.path.basename(a[0]), a[1], os.path.basename(a[2]) if a[2:] else '', '--write' if '--write' in a else '', '|', t[-300 if ok else -1500:].replace('\n', ' / '), flush=True)


def sha(p):
    with open(p, 'rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


def same(text, a, b):
    global good
    good &= a == b
    print('OK   ' if a == b else 'WRONG', text, flush=True)


os.makedirs(I)
T, DATA = I + r'\ROOTFS.HFS', I + r'\HD2DATA.BIN'
try:
    shutil.copyfile(W + r'\release-pack\ref\ROOTFS.HFS', T)
    root = sha(T)
    py(W + r'\cydia\tools\persist.py', 'create', I, '--mb', '320', '--write')
    was = [sha(DATA)]
    steps = sys.argv[1:]
    for n, s in enumerate(steps):
        py(into, 'run', s, T, need='PLAN OK')
        same('plan wrote nothing', sha(DATA), was[-1])
        py(into, 'run', s, T, '--write', undo=D + r'\%d.undo' % n, need='WRITTEN AND READ BACK OK')
        py(into, 'run', s, T, need='already')
        was.append(sha(DATA))
    py(W + r'\cydia\tools\persist.py', 'check', I, need=' 0 damaged')
    for n in reversed(range(len(steps))):
        py(into, 'undo', D + r'\%d.undo' % n, T, '--write', need='undone')
        same('undo byte for byte', sha(DATA), was[n])
    same('ROOTFS.HFS as before', sha(T), root)
finally:
    shutil.rmtree(D)
print('ALL AS IT MUST' if good else 'NOT ALL RIGHT')
