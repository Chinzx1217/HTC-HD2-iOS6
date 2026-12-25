"""test_gps.py IMAGE SCRATCH-DIR   card_gps.py on a copy of IMAGE (only read): refused without locationd, check writes nothing, write with undo file,
contents and rights, a setting that was there stays, "already installed", card_loc.py over it, undo in the reverse order: every used block as before. Idle."""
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
copy, u1, u2, TOOL = scratch + r'\GPS-TEST.HFS', scratch + r'\gps-1.bin', scratch + r'\gps-2.bin', K + r'\card_gps.py'
FILE, LIB = '/private/var/mobile/Library/Preferences/com.apple.locationd.plist', '/usr/lib/leo-wifiloc.dylib'
STEP, LOC = W + r'\out\b10_step.py', W + r'\gps\assist\card_loc.py'
assert not any(os.path.exists(p) for p in (copy, u1, u2))


def sha():
    """everything but the contents of free blocks: grow.py writes new files there and its undo leaves that data lying, no longer in use"""
    h = hashlib.sha256()
    v = hfs.Volume(copy)
    m, bs, n = v.alloc.read(), v.bs, v.total_blocks
    v.f.close()
    with open(copy, 'rb') as f:
        for at in range(0, n, 1024):
            b = bytearray(f.read(1024 * bs))
            for i in range(at, min(n, at + 1024)):
                if not m[i >> 3] >> (7 - (i & 7)) & 1:
                    b[(i - at) * bs:(i - at + 1) * bs] = bytes(len(b[(i - at) * bs:(i - at + 1) * bs]))
            h.update(b)
        h.update(f.read())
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
    return text


def there(path):
    v = hfs.Volume(copy)
    try:
        q = v.perms(v.lookup(path))
        return v.read_file(path), (q['uid'], q['gid'], q['mode'] & 0o7777)
    finally:
        v.f.close()


try:
    shutil.copyfile(image, copy)
    v = hfs.Volume(copy)
    try:
        v.lookup('/System/Library/LaunchDaemons/com.apple.locationd.plist')
        on = True
    except Exception:
        on = False
    v.f.close()
    if not on:
        run('locationd is not switched on', TOOL, copy)
        run('READ BACK OK', W + r'\compass\card_compass.py', copy, '--write')
    first = sha()
    run('PLAN OK', TOOL, copy)
    assert sha() == first
    run('WRITTEN AND READ BACK OK', STEP, TOOL, copy, '--write', undo=u1)
    now, rights = there(FILE)
    now = plistlib.loads(now)
    print('  ', sorted(now), rights)
    assert now['NmeaDeviceName'] == '/dev/cu.leogps' and now['NmeaHorizontalAccuracy'] == 30 and rights[0] == 501
    with open(W + r'\gps\assist\out\leo-wifiloc.dylib', 'rb') as f:
        assert there(LIB) == (f.read(), (0, 0, 0o755))
    second = sha()
    run('already installed', TOOL, copy, '--write')
    assert sha() == second
    text = run('', LOC, copy)
    if 'PLAN OK' in text:
        run('WRITTEN AND READ BACK OK', STEP, LOC, copy, '--write', undo=u2)
        run('already installed', TOOL, copy)
        run('already installed', LOC, copy)
        run('', W + r'\tools\undo.py', u2, copy, '--write')
        assert sha() == second
    else:
        print('   card_loc.py not tried over it (page of this image)')
    run('', W + r'\tools\undo.py', u1, copy, '--write')
    assert sha() == first
    print('ALL OK, undo gives every used block back')
finally:
    for p in (copy, u1, u2):
        if os.path.exists(p):
            os.remove(p)
