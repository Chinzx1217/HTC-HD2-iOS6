"""card_page2.py TARGET [--old] [--write]   only the page HTC HD2 of 28 December (Extras, SIM start, carriers), over the page on the phone (6A7A512A).
Five files, nothing else. Independent of wifi-1228\\card_wifi.py (that one changes HD2WiFiSettings.bundle). Works without the new leo-cell, leo-wifi-dhcp,
kernel or leo-search.dylib: what they would do is then not shown, or said to be not there yet.
--old: the page 6A7A512A again, as an ordinary write that also works after the phone has run. Its five files are those of out\\panel here; at the first
writing every file on the card is compared with them, so they are what was on the card.
Through cell\\calls\\card\\into_storage.py; without --write: plan and check only."""
import json
import os
import sys

sys.dont_write_bytecode = True
S = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(S))
sys.path.insert(0, W + r'\cell\calls\ios')
import steps as s  # noqa: E402

OLD, NEW = S, W + r'\cydia\apn-sim'                 # NEW is made by make_sim.py
BUNDLE = '/System/Library/PreferenceBundles/HD2Settings.bundle'


def page(folder):
    """name -> bytes, only if all five are the files that were made"""
    with open(folder + r'\TESTED.json') as f:
        tested = json.load(f)
    files = {}
    for n, h in tested.items():
        with open(folder + r'\out\panel\HD2Settings.bundle' + '\\' + n, 'rb') as f:
            files[n] = f.read()
        if s.sha(files[n]) != h:
            s.stop('%s\\%s is not the file that was made' % (os.path.basename(folder), n))
    return files


def plan(c, args):
    old, new = page(OLD), page(NEW)
    if set(old) != set(new) or len(new) != 5:
        s.stop('not five files')
    here, want = (new, old) if '--old' in args else (old, new)
    todo = {}
    for n, b in want.items():
        path = BUNDLE + '/' + n.replace('\\', '/')
        if not c.look(path):
            s.stop('the page HTC HD2 is not on this card')
        now = c.v.read_file(path)
        if now == b:
            continue
        if now != here[n]:
            s.stop('%s on the card is %s, not %s' % (n, s.sha(now)[:8].upper(), s.sha(here[n])[:8].upper()))
        todo[path] = b
    if not todo:
        return None
    for path, b in todo.items():
        c.put(path, b)
    return '%d files, page %s becomes %s' % (len(todo), s.sha(here['HD2Settings'])[:8].upper(), s.sha(want['HD2Settings'])[:8].upper())


if __name__ == '__main__':
    s.run(__doc__, plan, ('--old',))
