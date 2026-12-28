"""card_b24.py   cydia\\out\\emu\\b24-sd.qcow2 for the emulator start of B24: a copy of reader4-sd.qcow2 (only read) with, in its storage,
the compass (card_needle.py), home's library under its new path (card_lib2.py) and sim's page HTC HD2 (five files, over whatever page is there)."""
import json
import os
import sys

sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(H)
sys.path[:0] = [W + r'\storage2', W + r'\home1228\assistive', W + r'\compass\smooth', W + r'\libhash', W + r'\cydia\tools', W + r'\cell\calls\ios']
import emu_cydia as e  # noqa: E402
import bt_emu  # noqa: E402
import card_lib2  # noqa: E402
import card_needle  # noqa: E402
import steps as s  # noqa: E402
import through  # noqa: E402
from grow import Grow, check  # noqa: E402

A = W + r'\home1228\assistive\card_assistive.py'             # it starts by itself when imported: only its plan() is wanted
with open(A, encoding='utf-8') as f:
    text = f.read()
assert text.count('\ns.run(__doc__, plan)') == 1
assistive = {'__name__': 'card_assistive', '__file__': A}
exec(compile(text.replace('\ns.run(__doc__, plan)', ''), A, 'exec'), assistive)
PAGE = W + r'\cydia\apn-sim'                               # the folder of the page, or the kept copy of 19A26140
if not os.path.isfile(PAGE + r'\out\panel\HD2Settings.bundle\HD2Settings') or '--kept' in sys.argv:
    PAGE += r'\19A26140'


def page(c, _args):
    with open(PAGE + r'\TESTED.json') as f:
        want = json.load(f)
    n = 0
    for name, h in want.items():
        path = '/System/Library/PreferenceBundles/HD2Settings.bundle/' + name.replace('\\', '/')
        with open(PAGE + (r'\HD2Settings.bundle' if PAGE.endswith('19A26140') else r'\out\panel\HD2Settings.bundle') + '\\' + name, 'rb') as f:
            b = f.read()
        assert s.sha(b) == h, name
        if not c.look(path):
            print('page: NOT THERE', path)
            c.file(path, b, 0, 0, 0o755 if '.' not in os.path.basename(name) else 0o644)
        elif c.v.read_file(path) == b:
            continue
        else:
            c.put(path, b)
        n += 1
    return '%d files of the page HTC HD2' % n if n else None


def compass(c, args):
    """the test card has an older leo-back.dylib that card_needle.py does not know: only here it is replaced all the same"""
    with open(card_needle.NEW[0], 'rb') as f:
        new = f.read()
    if c.v.read_file(card_needle.FILE) != new:
        c.put(card_needle.FILE, new)
        return 'leo-back.dylib A7BE1954 (test card only)'
    return None


SOURCE = next((a for a in sys.argv[1:] if a.endswith('.qcow2')), r'reader4-sd.qcow2')
u, P = e.start(e.OUT + '\\' + SOURCE)
for name, plan in (('compass', compass), ('library', card_lib2.plan), ('page', page), ('AssistiveTouch', assistive['plan'])):
    v = through.Plain(P.open_view(e.RAW, True), True)
    c = Grow(v)
    try:
        say = plan(c, [])
    except SystemExit as x:
        print(name, 'LEFT OUT:', x)
        v.close()
        continue
    print(name, ':', say)
    if say:
        c.finish()
        print('  checked, %d records' % check(c, c.plan()))
        c.commit(v)
        v.flush()
    v.close()
    c = Grow(through.Plain(P.open_view(e.RAW), False))
    print('  second run:', plan(c, []))
out = e.OUT + r'\b24-sd.qcow2'
bt_emu.qcow2(out, e.RAW, u.changed(), u.card.size)
print(out, os.path.getsize(out))
u, P = e.start(out)                                         # read the finished image again
c = Grow(through.Plain(P.open_view(e.RAW), False))
print('finished image:', compass(c, []), card_lib2.plan(c, []), page(c, []), assistive['plan'](c, []))
