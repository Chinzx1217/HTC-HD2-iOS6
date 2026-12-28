"""card_radio_update.py TARGET [--old] [--write]   the Radio app that is on the card -> 1.1 of 28 Dec 2026: "107.3 MHz" in the middle, and the screen no longer waits for
the chip or for the sound session (menu). Only files of Radio.app that differ. TARGET = the mounted card like G:, or a bare ROOTFS.HFS.
With HD2DATA.BIN:  cell\\calls\\card\\into_storage.py run fm\\tools\\card_radio_update.py TARGET [--write]   (HD2_UNDO=FILE, a new file).
--old: the version of before again, as an ordinary write that also works after the phone has run
(music\\ios6\\tools\\wayback.py; HD2_OLD=FOLDER takes the files kept at the writing).
A card without the app: fm\\tools\\card_radio.py."""
import os
import sys

sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path[:0] = [W + r'\cell\calls\ios', W + r'\music', W + r'\music\ios6\tools']
import steps as s  # noqa: E402
import wayback  # noqa: E402

APP, SRC, PROGRAM = '/Applications/Radio.app', W + r'\fm\out\Radio.app', 'Radio'
NEW = '3f249f8973aea8481b08bfe6fad394e842aa849881f914fdfbbd382e0fc6a904'
KNOWN = {'015aa24ef6e9ae2c'}                         # the build of 26 Dec, first 16 digits


def plan(c, args):
    files = {}
    for top, _dirs, names in os.walk(SRC):
        for n in names:
            p = os.path.join(top, n)
            with open(p, 'rb') as f:
                files[os.path.relpath(p, SRC).replace('\\', '/')] = f.read()
    if s.sha(files[PROGRAM]) != NEW:
        s.stop('fm\\out\\Radio.app is not the checked build')
    if not c.look(APP + '/' + PROGRAM):
        s.stop('no Radio app on this card: card_radio.py puts it there')
    there = s.sha(c.v.read_file(APP + '/' + PROGRAM))
    print('Radio on the card %s, new %s' % (there[:16], NEW[:16]))
    if there != NEW and there[:16] not in KNOWN:
        s.stop('the Radio app on this card is one I do not know')
    if '--old' in args:
        return wayback.back(c, [APP + '/' + p for p in files], {APP + '/' + PROGRAM: tuple(KNOWN)}, s.stop)
    wayback.keep(c, args, [APP + '/' + p for p, data in files.items() if not c.look(APP + '/' + p) or c.v.read_file(APP + '/' + p) != data])
    n = []
    for p, data in sorted(files.items()):
        if not c.look(APP + '/' + p):
            c.file(APP + '/' + p, data, 0, 80, 0o664)
        elif c.v.read_file(APP + '/' + p) == data:
            continue
        else:
            c.put(APP + '/' + p, data)
        n.append(p)
    return 'Radio 1.1: ' + ', '.join(n) if n else None


if __name__ == '__main__':
    s.run(__doc__, plan, ('--old',))
