"""test_loc.py IMAGE SCRATCH-DIR   card_loc.py on copies of IMAGE (only read), once over the page of B12 and once over the page with Mobile Data
(cell\\ios\\card_cell.py first): refused without locationd, check, write with undo file, "already installed", contents and rights,
undo back to the same bytes. Writes TESTED.json with the sums of the tested files; without a pass it is taken away. Idle."""
import ctypes
import hashlib
import json
import os
import shutil
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
A = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
G = os.path.dirname(A)
W = os.path.dirname(G)
sys.path.insert(0, W + r'\wifi-panel\tools')
import hfs  # noqa: E402
image, scratch = sys.argv[1:]
os.makedirs(scratch, exist_ok=True)
copy, undo, TOOL = scratch + r'\LOC-TEST.HFS', scratch + r'\loc-undo.bin', A + r'\card_loc.py'
LANG, B = ('English', 'Japanese', 'zh_CN', 'zh_TW'), '/System/Library/PreferenceBundles/HD2Settings.bundle/'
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
    r = subprocess.run([sys.executable, '-B', *a], env=env, capture_output=True, encoding='utf-8', errors='replace', creationflags=0x40 | 0x08000000)
    text = (r.stdout + r.stderr).strip()
    assert want in text, text[-2000:]
    print('  ', want, '|', text.splitlines()[-1][:210], flush=True)


names = [r'\assist\out\leo-wifiloc.dylib', r'\xtra\out\leo-xtra']
for k in ('page-plain', 'page-cell'):
    names += ['\\' + k + r'\out\panel\HD2Settings.bundle\HD2Settings'] + ['\\' + k + r'\out\panel\HD2Settings.bundle\%s.lproj\HD2Settings.strings' % x for x in LANG]
with open(A + r'\TESTED.json', 'w') as f:
    json.dump({n: sha(G + n) for n in names}, f, indent=1)
good = False
try:
    for kind in ('page-plain', 'page-cell'):
        print(kind)
        shutil.copyfile(image, copy)
        run('locationd is not switched on', TOOL, copy)
        run('READ BACK OK', W + r'\compass\card_compass.py', copy, '--write')
        if kind == 'page-cell':
            run('READ BACK OK', W + r'\cell\ios\card_cell.py', copy, '--write')
        before = sha(copy)
        run('PLAN OK', TOOL, copy)
        assert sha(copy) == before
        run('WRITTEN AND READ BACK OK', W + r'\out\b10_step.py', TOOL, copy, '--write', journal=True)
        run('already installed', TOOL, copy)
        v = hfs.Volume(copy)
        want = {'/usr/lib/leo-wifiloc.dylib': names[0], '/usr/sbin/leo-xtra': names[1], B + 'HD2Settings': '\\' + kind + r'\out\panel\HD2Settings.bundle\HD2Settings'}
        want.update({B + x + '.lproj/HD2Settings.strings': '\\' + kind + r'\out\panel\HD2Settings.bundle\%s.lproj\HD2Settings.strings' % x for x in LANG})
        for p, n in want.items():
            with open(G + n, 'rb') as f:
                assert v.read_file(p) == f.read(), p
        for p in list(want)[:2]:
            q = v.perms(v.lookup(p))
            assert (q['uid'], q['gid'], q['mode'] & 0o7777) == (0, 0, 0o755), (p, q)
        v.f.close()
        run('', W + r'\tools\undo.py', undo, copy, '--write')
        assert sha(copy) == before
        print('   undo: byte for byte as before', flush=True)
        os.remove(copy)
        os.remove(undo)
    good = True
finally:
    for p in (copy, undo) + (() if good else (A + r'\TESTED.json',)):
        if os.path.exists(p):
            os.remove(p)
print('ALL OK')
