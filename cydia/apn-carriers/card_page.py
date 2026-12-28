"""card_page.py TARGET [--write]   the page HTC HD2 with the list of access points, over the page of 26 Dec (DF8B4A51 or 4FC42AA6). Five files, nothing else.
Through cell\\calls\\card\\into_storage.py; Without --write: plan and check only."""
import json
import os
import sys

sys.dont_write_bytecode = True
S = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(S))
sys.path.insert(0, W + r'\cell\calls\ios')
import steps as s  # noqa: E402

BUNDLE, WAS = '/System/Library/PreferenceBundles/HD2Settings.bundle', (
    'df8b4a512042c6aab227e67ed129e86dc13a0d61a89551ba67c707f646c0bf19', '4fc42aa61209582fbfc6e9af05829fef2a946b6252cf53ba1229982a311c7714')


def plan(c, _args):
    with open(S + r'\TESTED.json') as f:
        page = json.load(f)
    new = {}
    for n, h in page.items():
        with open(S + r'\out\panel\HD2Settings.bundle' + '\\' + n, 'rb') as f:
            new[BUNDLE + '/' + n.replace('\\', '/')] = f.read()
        if s.sha(new[BUNDLE + '/' + n.replace('\\', '/')]) != h:
            s.stop(n + ' is not the file that was tested')
    if len(new) != 5 or not all(c.look(p) for p in new):
        s.stop('the page HTC HD2 is not on this card')
    todo = [p for p, b in new.items() if c.v.read_file(p) != b]
    if not todo:
        return None
    now = s.sha(c.v.read_file(BUNDLE + '/HD2Settings'))
    if now not in WAS:
        s.stop('the page %s on the card is not the one this was made over (%s)' % (now[:8].upper(), WAS[0][:8].upper()))
    for p in todo:
        c.put(p, new[p])
    return 'page %s becomes %s' % (now[:8].upper(), page['HD2Settings'][:8].upper())


s.run(__doc__, plan)
