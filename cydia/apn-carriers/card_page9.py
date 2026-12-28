"""card_page9.py TARGET [--old] [--write]   the page HTC HD2 with the lock screen rows, App Switcher, the two choices of the Windows key 2G/3G closed and "Always Show" for the island (page 9), over the page of card_page8.py, card_page7.py
or one of those before it (B60F7F5D, AE9736C4, CE4A49E3, 901EB1E1, A819B5B9): all five files have to be of the same one.
Five files, nothing else. A row whose part is missing in the library is not shown.
--old with HD2_OLD=FOLDER: exactly the page that this step replaced (kept at the writing in HD2_UNDO + ".old"), also after the phone has run.
Through cell\\calls\\card\\into_storage.py; without --write: plan and check only."""
import json
import os
import sys

sys.dont_write_bytecode = True
S = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(S))
sys.path[:0] = [W + r'\cell\calls\ios', W + r'\music\ios6\tools']
import steps as s  # noqa: E402
import iosrun  # noqa: E402
import wayback  # noqa: E402

OLD, NEW = (W + r'\cydia\apn-sim', W + r'\cydia\apn-next', W + r'\cydia\apn-next3', W + r'\cydia\apn-next4', W + r'\cydia\apn-next5', W + r'\cydia\apn-next6', W + r'\cydia\apn-next7'), W + r'\cydia\apn-next8'     # NEW is made by make_sim.py with HD2_PAGE=apn-next8
BUNDLE = '/System/Library/PreferenceBundles/HD2Settings.bundle/'


def hashes(folder):
    with open(folder + r'\TESTED.json') as f:
        return {BUNDLE + n.replace('\\', '/'): h for n, h in json.load(f).items()}


def plan(c, args):
    new, was = hashes(NEW), [hashes(f) for f in OLD]
    if len(new) != 5 or any(set(w) != set(new) for w in was):
        s.stop('not five files')
    if '--old' in args:
        if not os.environ.get('HD2_OLD'):
            s.stop('--old needs HD2_OLD=FOLDER, the files kept when this step was written (HD2_UNDO + ".old")')
        return wayback.back(c, list(new), {p: tuple(w[p] for w in was) for p in new}, s.stop)
    iosrun.need(s, NEW + r'\IOS_RUN.json', {p[len(BUNDLE):]: h for p, h in new.items()})
    now = {}
    for p in new:
        if not c.look(p):
            s.stop('the page HTC HD2 is not on this card')
        now[p] = s.sha(c.v.read_file(p))
    if now == new:
        return None
    if now not in was:
        s.stop('the page on the card is %s, or its files are not of one page; this was made over %s'
               % (now[BUNDLE + 'HD2Settings'][:8].upper(), ' or '.join(w[BUNDLE + 'HD2Settings'][:8].upper() for w in was)))
    todo = {}
    for p, h in new.items():
        with open(NEW + r'\out\panel\HD2Settings.bundle' + '\\' + p[len(BUNDLE):].replace('/', '\\'), 'rb') as f:
            b = f.read()
        if s.sha(b) != h:
            s.stop('%s is not the file that was made' % p)
        if now[p] != h:
            todo[p] = b
    wayback.keep(c, args, list(todo))
    for p, b in todo.items():
        c.put(p, b)
    return '%d files, page %s becomes %s' % (len(todo), now[BUNDLE + 'HD2Settings'][:8].upper(), new[BUNDLE + 'HD2Settings'][:8].upper())


if __name__ == '__main__':
    s.run(__doc__, plan, ('--old',))
