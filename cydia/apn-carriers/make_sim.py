r"""make_sim.py [MODULE ...]   the page HTC HD2 with the SIM start -> ..\apn-next\out\panel, ..\apn-next\TESTED.json
(HD2_PAGE=NAME: another folder; never ..\apn-sim, that is the page A819B5B9 on the phone), with make.py of this folder (only read; its out and TESTED.json
stay what is on the phone). Order: the page of common2-songs has to come out as it was; then the page on the phone (6A7A512A) from its four modules; only then
the new one, with sim_edits.py in place of carrier_edits.py and the MODULEs of other helpers after it. Idle; ends if out\BUILD.lock is there."""
import ctypes
import json
import os
import sys

sys.dont_write_bytecode = True
ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
S = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(S))
V2 = os.path.dirname(S) + '\\' + os.environ.get('HD2_PAGE', 'apn-next')     # only output; as deep below work as this folder, the tools and the #include count on it
if os.path.normcase(os.path.abspath(V2)) in [os.path.normcase(os.path.dirname(S) + x) for x in (r'\apn-sim', r'\apn-carriers', r'\apn', r'\switch')]:
    sys.exit('that folder holds a page that is needed')
os.makedirs(V2, exist_ok=True)
tool = S + r'\make.py'
with open(tool, encoding='utf-8') as f:
    t = f.read()
for a, b in (('PRIO = 0x4000', 'PRIO = 0x40'), (r"BASE, OUT, MADE = C + r'\made\panel', S + r'\out', S + r'\made\panel'", r"BASE, OUT, MADE = C + r'\made\panel', %r + r'\out', %r + r'\made\panel'" % (V2, V2)),
             ('("M = Path(__file__).resolve().parents[1]\\ntool = M.parent /", "M = Path(%r)\\ntool = Path(%r) /" % (S, H))',
              '("M = Path(__file__).resolve().parents[1]\\ntool = M.parent /", "M = Path(%%r)\\ntool = Path(%%r) /" %% (%r, H))' % V2)):
    assert t.count(a) == 1, a
    t = t.replace(a, b)
at = t.index('\na = sys.argv[1:]\n')
g = {'__file__': tool, '__name__': 'page_make'}
exec(compile(t[:at], tool, 'exec'), g)
sys.path.insert(0, g['H'] + r'\tools')
import buildlock  # noqa: E402
if buildlock.held():
    sys.exit('out\\BUILD.lock is there')


def made(parts):
    g['source'](parts)
    b = g['build'](parts)
    return b, {n: g['sha'](b + '\\' + n) for n in g['NAMES']}


m = g['module']
if made([])[1] != g['KNOWN']:
    sys.exit('the page as it was does not come out: tools or source have changed; nothing made')
print('page of common2-songs: the same, 5 files', flush=True)
same = [S + r'\page_edits.py', S + r'\apn_edits.py', W + r'\flashlight-level\page\torch_edits.py', W + r'\winkey\screen\screen_edits.py']
with open(S + r'\TESTED.json') as f:
    phone = json.load(f)
got = made([m(p) for p in same + [S + r'\carrier_edits.py']])[1]
if got != phone:
    sys.exit('the page on the phone does not come out: %s' % got['HD2Settings'])
print('page on the phone: the same, 5 files', got['HD2Settings'][:8].upper(), flush=True)
b, got = made([m(p) for p in same + [S + r'\sim_edits.py']] + [m(os.path.abspath(p)) for p in sys.argv[1:]])
g['test']()
with open(V2 + r'\TESTED.json', 'w') as f:
    json.dump(got, f, indent=1)
print('new page', got['HD2Settings'].upper(), os.path.getsize(b + r'\HD2Settings'), 'bytes')
