r"""make_page.py   page HTC HD2: first cydia\apn-next8 (017624C2) unchanged, has to come out byte for byte; then with apply_page.py -> freq1230\page\out\panel.
Uses build() of cydia\apn-carriers\make.py (only read). Idle; ends if out\BUILD.lock is there."""
import ctypes
import json
import os
import shutil
import subprocess
import sys
import types
sys.dont_write_bytecode = True
ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
ctypes.windll.kernel32.SetProcessAffinityMask(ctypes.c_void_p(-1), 8)
F = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(F)
S, V2, OLD = W + r'\cydia\apn-carriers', F + r'\page', W + r'\cydia\apn-next8'
tool = S + r'\make.py'
t = open(tool, encoding='utf-8').read()
for a, b in (('PRIO = 0x4000', 'PRIO = 0x40'), (r"BASE, OUT, MADE = C + r'\made\panel', S + r'\out', S + r'\made\panel'", r"BASE, OUT, MADE = C + r'\made\panel', %r + r'\out', %r + r'\made\panel'" % (V2, V2)),
             ('("M = Path(__file__).resolve().parents[1]\\ntool = M.parent /", "M = Path(%r)\\ntool = Path(%r) /" % (S, H))',
              '("M = Path(__file__).resolve().parents[1]\\ntool = M.parent /", "M = Path(%%r)\\ntool = Path(%%r) /" %% (%r, H))' % V2)):
    assert t.count(a) == 1, a
    t = t.replace(a, b)
g = {'__file__': tool, '__name__': 'page_make'}
exec(compile(t[:t.index('\na = sys.argv[1:]\n')], tool, 'exec'), g)
sys.path.insert(0, g['H'] + r'\tools')
import buildlock  # noqa: E402
if buildlock.held():
    sys.exit('out\\BUILD.lock is there')
MADE = V2 + r'\made\panel'
STANDARD = ('HD2CheckPages.inc', 'HD2CellPage.inc', 'HD2CameraPage.inc', 'HD2FmPage.inc')


def made():
    inc = [n for n in sorted(os.listdir(MADE)) if n.endswith('.inc') and n not in STANDARD]
    b = g['build']([types.SimpleNamespace(C_FILES=['hd2s_cydia.c'], INC_FILES=inc)])
    return {n: g['sha'](b + '\\' + n) for n in g['NAMES']}


shutil.rmtree(MADE, ignore_errors=True)
shutil.copytree(OLD + r'\made\panel', MADE, ignore=shutil.ignore_patterns('__pycache__'))
got, was = made(), json.load(open(OLD + r'\TESTED.json'))
print('unchanged:', got['HD2Settings'][:8], 'tested:', was['HD2Settings'][:8], flush=True)
if got != was:
    sys.exit('the page as it was does not come out; nothing more made')
r = subprocess.run([sys.executable, '-B', F + r'\apply_page.py', 'write', MADE, '-'], capture_output=True, text=True)
print((r.stdout + r.stderr).strip(), flush=True)
if r.returncode:
    sys.exit(1)
got = made()
g['test']()
json.dump(got, open(V2 + r'\BUILT.json', 'w'), indent=1)
print(json.dumps(got, indent=1))
