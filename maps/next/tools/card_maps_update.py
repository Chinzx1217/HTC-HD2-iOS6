"""card_maps_update.py TARGET [--old] [--write]   our Maps app that is on the card (1.0 or 1.1) -> 1.2 of 28 Dec 2026: the look of iOS 6's Maps.
Icon, small icon and start picture are copied from Apple's own Maps.app on the same volume; no file of Apple is in our folders. Only files that differ.
TARGET = the mounted card like G:, or a bare ROOTFS.HFS. With HD2DATA.BIN:
cell\\calls\\card\\into_storage.py run maps\\next\\tools\\card_maps_update.py TARGET [--write]   (HD2_UNDO=FILE, a new file).
--old: the version of before again, as an ordinary write that also works after the phone has run
(music\\ios6\\tools\\wayback.py; HD2_OLD=FOLDER takes the files kept at the writing).
A card without the app: maps\\next\\tools\\card_app.py."""
import os
import sys

sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path[:0] = [W + r'\cell\calls\ios', W + r'\music', W + r'\music\ios6\tools']
import steps as s  # noqa: E402
import wayback  # noqa: E402

APP, SRC, PROGRAM = '/Applications/HD2Maps.app', W + r'\maps\next\out\HD2Maps.app', 'HD2Maps'
NEW = '6f0be130ca7bb79167debe6474bf67b900999b96f719df25012b3d7a9054f62f'
KNOWN = {'265aa9fa46b007b3': '1.0', '05fd7ff0c01a19d4': '1.1'}
THEIRS = {'Icon.png': 'Icon.png', 'Icon-Small.png': 'Icon-29.png', 'Default.png': 'Default-no3D~iphone.png'}


def plan(c, args):
    files = {}
    for top, _dirs, names in os.walk(SRC):
        for n in names:
            p = os.path.join(top, n)
            with open(p, 'rb') as f:
                files[os.path.relpath(p, SRC).replace('\\', '/')] = f.read()
    if s.sha(files[PROGRAM]) != NEW:
        s.stop('maps\\next\\out\\HD2Maps.app is not the checked build')
    for ours, apple in THEIRS.items():
        files[ours] = c.v.read_file('/Applications/Maps.app/' + apple)
        assert files[ours][:4] == b'\x89PNG'
    if not c.look(APP + '/' + PROGRAM):
        s.stop('our Maps app is not on this card: card_app.py puts it there')
    there = s.sha(c.v.read_file(APP + '/' + PROGRAM))
    print('Maps on the card %s, new %s' % (there[:16], NEW[:16]))
    if there != NEW and there[:16] not in KNOWN:
        s.stop('the Maps app on this card is one I do not know')
    caches = '/private/var/mobile/Library/Caches'
    if c.look(caches):
        kept = [r['name'] for r in c.v.listdir(caches) if 'springboard-imagecache' in r['name'].lower()]
        print('SpringBoard keeps drawn icons on this card: %s' % (', '.join(kept) + ' (the home screen may show the old icon until it draws it again)' if kept else 'no'))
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
    return 'Maps 1.2: ' + ', '.join(n) if n else None


if __name__ == '__main__':
    s.run(__doc__, plan, ('--old',))
