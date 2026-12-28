"""card_assistive.py TARGET [--write] [--old]   AssistiveTouch round instead of too tall: the pictures of home1228\\assistive\\out over Apple's own ones.
Only pictures in /System/Library/CoreServices/AssistiveTouch.app, same names and sizes, no program. --old puts Apple's pictures back (assistive\\apple, copied from RUN55 by make.py).
Through cell\\calls\\card\\into_storage.py run; without --write: plan and check only. Works with every kernel; seen after a restart."""
import json
import os
import sys

sys.dont_write_bytecode = True
S = os.path.dirname(os.path.realpath(__file__))
W = os.path.dirname(os.path.dirname(S))
sys.path.insert(0, W + r'\cell\calls\ios')
import steps as s  # noqa: E402

APP = '/System/Library/CoreServices/AssistiveTouch.app/'
OLD = '--old' in sys.argv
if OLD:
    sys.argv.remove('--old')


def plan(c, _args):
    with open(S + r'\out\table.json') as g:
        table = json.load(g)
    todo = {}
    for n, (was, new) in table.items():
        with open(S + ('\\apple\\' if OLD else '\\out\\') + n, 'rb') as g:
            b = g.read()
        if s.sha(b) != (was if OLD else new):
            s.stop(n + ' is not the known picture')
        now = c.v.read_file(APP + n)
        if s.sha(now) not in (was, new):
            s.stop(n + ' on the card is another one than expected')
        if now != b:
            todo[APP + n] = b
    if not todo:
        return None
    for p, b in todo.items():
        c.put(p, b)
    return '%d pictures of AssistiveTouch, %s' % (len(todo), "Apple's own" if OLD else 'in the right shape')


s.run(__doc__, plan)
