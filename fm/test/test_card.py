"""test_card.py IMAGE SCRATCH   card_radio.py on a copy of IMAGE (only read): fresh, and over the first version; into ROOTFS.HFS and through into_storage.py; undone byte for byte."""
import ctypes, hashlib, os, plistlib, shutil, subprocess, sys
from pathlib import Path
from PIL import Image
ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x4000)
FM = Path(__file__).resolve().parents[1]
W = FM.parent
S = Path(sys.argv[2]).resolve() / 'card-test'
S.mkdir(parents=True)
ROOT, DATA = S / 'ROOTFS.HFS', S / 'HD2DATA.BIN'
TOOL, INTO, UNDO, B10 = FM / 'tools/card_radio.py', W / 'cell/calls/card/into_storage.py', W / 'tools/undo.py', W / 'out/b10_step.py'


def sha(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        while b := f.read(1 << 22):
            h.update(b)
    return h.hexdigest()


def run(want, *a, journal=None):
    env = {**os.environ, 'PYTHONIOENCODING': 'utf-8'}
    env.pop('HD2_UNDO', None)
    if journal:
        env['HD2_UNDO'] = str(journal)
    r = subprocess.run([sys.executable, '-B', *map(str, a)], env=env, capture_output=True, encoding='utf-8', errors='replace')
    text = (r.stdout + r.stderr).strip()
    assert want in text, (a, text[-3000:])
    print('  ', [x for x in text.splitlines() if want in x][-1][:200], flush=True)


try:
    shutil.copyfile(sys.argv[1], ROOT)
    old = S / 'old'                                     # the first version: square icons, version 1, no Icon-Small
    shutil.copytree(FM / 'out/Radio.app', old / 'Radio.app')
    for n in ('Icon-Small.png', 'Icon-Small@2x.png'):
        (old / 'Radio.app' / n).unlink()
    for n, s in (('Icon.png', 57), ('Icon@2x.png', 114)):
        Image.open(old / 'Radio.app' / n).convert('RGB').resize((s, s)).save(old / 'Radio.app' / n)
    p = old / 'Radio.app/Info.plist'
    i = plistlib.loads(p.read_bytes())
    i.update(CFBundleVersion='1', CFBundleShortVersionString='1.0', CFBundleIconFiles=['Icon.png', 'Icon@2x.png'])
    p.write_bytes(plistlib.dumps(i, fmt=plistlib.FMT_BINARY))
    t = TOOL.read_text(encoding='utf-8')
    a = 'W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))'
    assert t.count(a) == 1 and t.count(", 'Icon-Small.png', 'Icon-Small@2x.png'} |") == 1
    first = old / 'card_first.py'
    first.write_text(t.replace(a, 'W = %r' % str(W)).replace(", 'Icon-Small.png', 'Icon-Small@2x.png'} |", '} |'), encoding='utf-8')
    t0 = sha(ROOT)
    print('A fresh, ROOTFS.HFS')
    run('PLAN OK', TOOL, ROOT)
    run('WRITTEN AND READ BACK OK', B10, TOOL, ROOT, '--write', journal=S / 'a')
    run('already installed', TOOL, ROOT)
    run('undone', UNDO, S / 'a', ROOT, '--write')
    assert sha(ROOT) == t0
    print('B over the first version, ROOTFS.HFS')
    run('WRITTEN AND READ BACK OK', B10, first, ROOT, '--write', journal=S / 'b0')
    t1 = sha(ROOT)
    run('PLAN OK', TOOL, ROOT)
    assert sha(ROOT) == t1
    run('WRITTEN AND READ BACK OK', B10, TOOL, ROOT, '--write', journal=S / 'b')
    run('already installed', TOOL, ROOT)
    run('undone', UNDO, S / 'b', ROOT, '--write')
    assert sha(ROOT) == t1
    print('C over the first version, HD2DATA.BIN')
    run('WRITTEN AND READ BACK OK', W / 'cydia/tools/persist.py', 'create', S, '--mb', '320', '--write')
    d0 = sha(DATA)
    run('HD2DATA.BIN', TOOL, ROOT, '--write', journal=S / 'never')
    assert sha(ROOT) == t1 and sha(DATA) == d0
    run('PLAN OK', INTO, 'run', TOOL, ROOT)
    run('WRITTEN AND READ BACK OK', INTO, 'run', TOOL, ROOT, '--write', journal=S / 'c')
    run('already installed', INTO, 'run', TOOL, ROOT)
    run(' 0 damaged, 0 slots used twice, 0 pages of sealed', W / 'cydia/tools/persist.py', 'check', S)
    assert sha(ROOT) == t1
    run('undone', INTO, 'undo', S / 'c', ROOT, '--write')
    assert sha(ROOT) == t1 and sha(DATA) == d0
    print('ALL OK')
finally:
    shutil.rmtree(S, ignore_errors=True)
