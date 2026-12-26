"""card_test.py [ROOTFS.HFS]   the card step on a copy of ROOTFS.HFS (default release-pack\\ref\\ROOTFS.HFS, only read), 1.8 GB in out\\card, removed at the end:
A  plan, write, again, an older version made new, then both undone: the whole file must be as before
B  the same with HD2DATA.BIN (320 MB, made here) beside it, through cell\\calls\\card\\into_storage.py: alone refused, ROOTFS.HFS never changed,
   the app reads back from HD2DATA.BIN with the right owner and mode, both undone: HD2DATA.BIN as before"""
import hashlib
import os
import shutil
import subprocess
import sys

sys.dont_write_bytecode = True
H = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.path.dirname(H)
SRC = sys.argv[1] if sys.argv[1:] else W + r'\release-pack\ref\ROOTFS.HFS'
D = H + r'\out\card'
HFS = D + r'\ROOTFS.HFS'
STEP = """
import runpy, sys
sys.path.insert(0, %r)
import card_share as c
c.SRC = sys.argv.pop(1)
c.s.run('', c.plan)
""" % (H + r'\tools')
sys.path[:0] = [W + r'\cydia\tools', W + r'\wifi-panel\tools']


def sha(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        while b := f.read(1 << 22):
            h.update(b)
    return h.hexdigest()


def run(want, *a, undo=None):
    env = dict(os.environ, PYTHONIOENCODING='utf-8')
    env.pop('HD2_UNDO', None)
    if undo:
        env['HD2_UNDO'] = undo
    r = subprocess.run([sys.executable, '-B', *a], env=env, capture_output=True, text=True, encoding='utf-8')
    print('  ', (r.stdout + r.stderr).strip().splitlines()[-1][:220], flush=True)
    assert want in r.stdout + r.stderr, (want, r.stdout[-1500:], r.stderr[-1500:])


shutil.rmtree(D, ignore_errors=True)
os.makedirs(D)
try:
    shutil.copyfile(SRC, HFS)
    was = sha(HFS)
    card, app, old = H + r'\tools\card_share.py', H + r'\out\WiFiShare.app', D + r'\old\WiFiShare.app'
    shutil.copytree(app, old)
    with open(old + r'\page.html', 'ab') as f:
        f.write(b'<!-- older, longer -->' * 2000)
    with open(D + r'\step.py', 'w') as f:
        f.write(STEP)
    run('PLAN OK', card, HFS)
    assert sha(HFS) == was, 'the plan wrote something'
    run('WRITTEN AND READ BACK OK', W + r'\out\b10_step.py', D + r'\step.py', old, HFS, '--write', undo=D + r'\u1.bin')
    first = sha(HFS)
    run('0 new files, 1 changed', card, HFS)
    run('WRITTEN AND READ BACK OK', W + r'\out\b10_step.py', card, HFS, '--write', undo=D + r'\u2.bin')
    run('already installed', card, HFS)
    run('can be undone', W + r'\tools\undo.py', D + r'\u2.bin', HFS)
    run('undone', W + r'\tools\undo.py', D + r'\u2.bin', HFS, '--write')
    assert sha(HFS) == first
    run('undone', W + r'\tools\undo.py', D + r'\u1.bin', HFS, '--write')
    assert sha(HFS) == was, 'NOT the same bytes as before'
    print('A OK: same bytes as before,', was[:8], flush=True)
    os.remove(D + r'\u1.bin'), os.remove(D + r'\u2.bin')

    import hfs
    import persist
    data, keep, into = D + r'\HD2DATA.BIN', W + r'\cydia\tools\persist.py', W + r'\cell\calls\card\into_storage.py'
    run('WRITTEN AND READ BACK OK', keep, 'create', D, '--mb', '320', '--write')
    empty = sha(data)
    run('HD2DATA.BIN', card, HFS, '--write', undo=D + r'\never.bin')
    assert sha(data) == empty and not os.path.exists(D + r'\never.bin')
    # one more file: sys.argv of the script is SCRIPT TARGET words, so the old app is named in the script itself
    with open(D + r'\step.py', 'w') as f:
        f.write(STEP.replace('sys.argv.pop(1)', repr(old)))
    run('PLAN OK', into, 'run', card, HFS)
    assert sha(data) == empty, 'the plan wrote something'
    run('WRITTEN AND READ BACK OK', into, 'run', D + r'\step.py', HFS, '--write', undo=D + r'\u1.bin')
    first = sha(data)
    run('0 new files, 1 changed', into, 'run', card, HFS)
    run('WRITTEN AND READ BACK OK', into, 'run', card, HFS, '--write', undo=D + r'\u2.bin')
    run('already installed', into, 'run', card, HFS)
    view = persist.open_view(D)
    v = hfs.Volume(view)
    for top, _dirs, names in os.walk(app):
        for n in names:
            p = os.path.join(top, n)
            inside = '/Applications/WiFiShare.app/' + os.path.relpath(p, app).replace('\\', '/')
            with open(p, 'rb') as f:
                assert v.read_file(inside) == f.read(), inside
            q = v.perms(v.lookup(inside))
            assert (q['uid'], q['gid'], q['mode'] & 0o7777) == (0, 80, 0o775 if n == 'WiFiShare' else 0o664), inside
    view.close()
    run(' 0 damaged, 0 slots used twice, 0 pages of sealed', keep, 'check', D)
    run('undone', into, 'undo', D + r'\u2.bin', HFS, '--write')
    assert sha(data) == first
    run('undone', into, 'undo', D + r'\u1.bin', HFS, '--write')
    assert sha(data) == empty and sha(HFS) == was, 'NOT the same bytes as before'
    print('B OK: HD2DATA.BIN and ROOTFS.HFS as before')
    print('ALL OK')
finally:
    shutil.rmtree(D, ignore_errors=True)
