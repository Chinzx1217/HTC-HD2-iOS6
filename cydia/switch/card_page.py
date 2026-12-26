"""card_page.py TARGET [--write]   the page "HTC HD2" with the switch "Show Cydia" (make.py) and its helper /usr/libexec/leo-cydia (setuid root)
over the page of 25 Dec, 22:31 (01251147). Six files, nothing else is touched. Goes into ROOTFS.HFS: BEFORE HD2DATA.BIN is made.
TARGET = the mounted card like X:, or a bare ROOTFS.HFS.  Without --write: plan and check only.
On a drive --write needs HD2_UNDO=FILE, a new file; tools\\undo.py puts the old bytes back (before anything else is written to the card)."""
import json
import os
import sys

sys.dont_write_bytecode = True
S = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(S))
sys.path.insert(0, W + r'\cell\calls\ios')
import steps as s  # noqa: E402

BUNDLE, TOOL = '/System/Library/PreferenceBundles/HD2Settings.bundle', '/usr/libexec/leo-cydia'
with open(W + r'\hd2-settings\common2-songs\TESTED.json') as f:
    WAS = json.load(f)
EARLIER = {'8f241b8129e9'}                  # pages of earlier make.py runs of this folder that are on a card: first 12 letters


def tested(path, want):
    with open(path, 'rb') as f:
        b = f.read()
    if s.sha(b) != want:
        s.stop(path + ' is not the file that was tested')
    return b


def plan(c, _args):
    with open(S + r'\TESTED.json') as f:
        page = json.load(f)
    with open(S + r'\HELPER.json') as f:
        tool = tested(S + r'\out\leo-cydia', json.load(f)['leo-cydia'])
    new = {BUNDLE + '/' + n.replace('\\', '/'): tested(S + r'\out\panel\HD2Settings.bundle' + '\\' + n, h) for n, h in page.items()}
    if len(new) != 5 or not all(c.look(p) for p in new):
        s.stop('the page HTC HD2 is not on this card')
    there = c.look(TOOL)
    same = [p for p, b in new.items() if c.v.read_file(p) == b]
    if len(same) == 5 and there and c.v.read_file(TOOL) == tool:
        return None
    now = s.sha(c.v.read_file(BUNDLE + '/HD2Settings'))
    if len(same) != 5 and now != WAS['HD2Settings'] and now[:12] not in EARLIER:
        s.stop('the page %s on the card is not the one this was made over (%s)' % (now[:8].upper(), WAS['HD2Settings'][:8].upper()))
    for p, b in new.items():
        if p not in same:
            c.put(p, b)
    if there:
        c.put(TOOL, tool)
        old = c.v.perms(c.v.lookup(TOOL))
        if (old['uid'], old['mode']) != (0, 0o104755):
            s.stop(TOOL + ' is there with other rights')
    else:
        c.file(TOOL, tool, 0, 0, 0o4755)
    return 'page %s becomes %s, helper %s' % (now[:8].upper(), page['HD2Settings'][:8].upper(), s.sha(tool)[:8].upper())


s.run(__doc__, plan)
