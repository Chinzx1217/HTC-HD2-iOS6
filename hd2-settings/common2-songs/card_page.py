"""card_page.py TARGET [--write]   the ONE bundle "HTC HD2" (common2-songs\\make.py: common2 of 25 Dec 20:37 plus the folder Music on the PC) over any page of 25 Dec: 3638F160 (the common page), 524FA74C,
83F52386 (Wi-Fi Location), 6B7D7C5D (Mobile Data), F326928E (both). Only the page's program and its four text files; nothing else is touched.
TARGET = the mounted card like G:, or a bare ROOTFS.HFS.  Without --write: plan and check only.
On a drive --write needs HD2_UNDO=FILE, a new file; tools\\undo.py puts the old bytes back (before anything else is written to the card).
With HD2DATA.BIN on the card (storage on): cell\\calls\\card\\into_storage.py run THIS TARGET [--write], and its undo.
AFTER gps\\assist\\card_loc.py and cell\\calls\\ios\\card_cell_common.py, if those are to come: they do not know this page and stop before it."""
import json
import os
import sys

sys.dont_write_bytecode = True
C = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(C))
sys.path.insert(0, W + r'\cell\calls\ios')
import steps as s  # noqa: E402

BUNDLE = '/System/Library/PreferenceBundles/HD2Settings.bundle'
PAGES = {'3638f1607a6a', '524fa74c37c9', '83f52386e373', '6b7d7c5da5ec', 'f326928e3563', '66e467d7cc00', '685312c3877e'}    # the last one: common2 without the folder Music


def plan(c, _args):
    with open(C + r'\TESTED.json') as f:
        tested = json.load(f)
    new = {}
    for name, want in tested.items():
        with open(C + r'\out\panel\HD2Settings.bundle' + '\\' + name, 'rb') as f:
            b = f.read()
        if s.sha(b) != want:
            s.stop(name + ' is not the file that was tested')
        new[BUNDLE + '/' + name.replace('\\', '/')] = b
    if len(new) != 5 or not all(c.look(p) for p in new):
        s.stop('the page HTC HD2 is not on this card')
    if all(c.v.read_file(p) == b for p, b in new.items()):
        return None
    now = s.sha(c.v.read_file(BUNDLE + '/HD2Settings'))[:12]
    if now not in PAGES:
        s.stop('the page %s on the card is not one this was made over' % now[:8].upper())
    for p, b in new.items():
        if c.v.read_file(p) != b:
            c.put(p, b)
    return 'page %s becomes %s' % (now[:8].upper(), tested['HD2Settings'][:8].upper())


s.run(__doc__, plan)
