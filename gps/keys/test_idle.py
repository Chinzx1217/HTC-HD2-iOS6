"""test_idle.py IMAGE SCRATCH-DIR   card_idle.py on a copy of IMAGE (only read): refused without locationd, check writes nothing, write with undo
file, contents and rights, "already installed", --names over it, undo in the reverse order to the same bytes, refused on a drive. Idle."""
import ctypes
import hashlib
import os
import plistlib
import shutil
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
K = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(K))
sys.path.insert(0, W + r'\wifi-panel\tools')
import hfs  # noqa: E402
image, scratch = sys.argv[1:]
os.makedirs(scratch, exist_ok=True)
copy, u1, u2, TOOL = scratch + r'\IDLE-TEST.HFS', scratch + r'\idle-1.bin', scratch + r'\idle-2.bin', K + r'\card_idle.py'
FILE = '/private/var/mobile/Library/Preferences/com.apple.locationd.plist'
assert not any(os.path.exists(p) for p in (copy, u1, u2))


def sha():
    h = hashlib.sha256()
    with open(copy, 'rb') as f:
        while b := f.read(1 << 22):
            h.update(b)
    return h.hexdigest()


def run(want, *a, undo=None):
    env = {k: v for k, v in os.environ.items() if k != 'HD2_UNDO'}
    env['PYTHONIOENCODING'] = 'utf-8'
    if undo:
        env['HD2_UNDO'] = undo
    r = subprocess.run([sys.executable, '-B', *a], env=env, capture_output=True, encoding='utf-8', errors='replace', creationflags=0x40 | 0x08000000)
    text = (r.stdout + r.stderr).strip()
    assert want in text, text[-2000:]
    print('  ', want, '|', (text.splitlines() or [''])[-1][:230], flush=True)


def there():
    v = hfs.Volume(copy)
    try:
        q = v.perms(v.lookup(FILE))
        return plistlib.loads(v.read_file(FILE)), (q['uid'], q['gid'], q['mode'] & 0o7777)
    finally:
        v.f.close()


STEP = W + r'\out\b10_step.py'
try:
    shutil.copyfile(image, copy)
    run('locationd is not switched on', TOOL, copy)
    run('READ BACK OK', W + r'\compass\card_compass.py', copy, '--write')
    first = sha()
    run('PLAN OK', TOOL, copy)
    assert sha() == first
    run('WRITTEN AND READ BACK OK', STEP, TOOL, copy, '--write', undo=u1)
    now, rights = there()
    print('  ', now, rights)
    assert now['AutoShutdownDelay'] == 3 and 'NmeaDeviceName' not in now and rights == (501, 501, 0o644)
    run('already installed', TOOL, copy)
    second = sha()
    run('WRITTEN AND READ BACK OK', STEP, TOOL, copy, '--names', '--write', undo=u2)
    now, rights = there()
    assert now['AutoShutdownDelay'] == 3 and now['NmeaDeviceName'] == '/dev/cu.leogps' and now['NmeaHorizontalAccuracy'] == 30 and rights[0] == 501
    run('', W + r'\tools\undo.py', u2, copy, '--write')
    assert sha() == second
    run('', W + r'\tools\undo.py', u1, copy, '--write')
    assert sha() == first
    print('ALL OK, undo gives the same bytes')
finally:
    for p in (copy, u1, u2):
        if os.path.exists(p):
            os.remove(p)
