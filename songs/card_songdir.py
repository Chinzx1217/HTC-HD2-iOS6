"""card_songdir.py TARGET [--write]   the folder /private/var/mobile/Media/Music, where the HD2's own Music app plays from. For permanent storage OFF.
Only over our own player (its program reads that folder); no importer, no daemon, no library. HD2_SONGS=FILE|FILE... also puts these songs into it.
TARGET = the mounted card like G:, or a bare ROOTFS.HFS. Without --write: plan and check only. A drive needs HD2_UNDO=FILE, a new file; run it with
out\\b10_step.py, back with tools\\undo.py."""
import os
import sys

sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path[:0] = [W + r'\cell\calls\ios', W + r'\music']
import steps as s  # noqa: E402
from hfs_add import hfs_name  # noqa: E402

PLAYER, FOLDER = '/Applications/Music~iphone.app/Music~iphone', '/private/var/mobile/Media/Music'


def plan(c, _args):
    program = c.v.read_file(PLAYER)
    if FOLDER.encode() + b'\0' not in program:
        s.stop('the Music app on this card (%s) does not play from Media/Music' % s.sha(program)[:8].upper())
    new = not c.look(FOLDER)
    there = {} if new else {r['name'].lower(): FOLDER + '/' + r['name'] for r in c.v.listdir(FOLDER)}
    c.folder(FOLDER, 501, 501)
    keep, count = c.v.total_blocks // 20 + 64, 0            # above the mark where iOS calls the volume full
    for path in filter(None, os.environ.get('HD2_SONGS', '').split('|')):
        name = hfs_name(os.path.basename(path))
        with open(path, 'rb') as f:
            data = f.read()
        if name.lower() in there:
            old = there[name.lower()]
            same = old is None or c.v.read_file(old) == data
            print('  %s: %s' % (name, 'already there' if same else 'ANOTHER FILE HAS THIS NAME, left out; rename it'))
        elif c.free - -(-len(data) // c.bs) < keep:
            print('NO ROOM: ' + name)
        else:
            c.file(FOLDER + '/' + name, data, 501, 501, 0o644)
            there[name.lower()] = None
            count += 1
            print('  Music/%s, %d KB' % (name, len(data) >> 10))
    print('about %d MB more for songs' % (max(c.free - keep, 0) * c.bs >> 20))
    return 'folder Media/Music%s, %d song(s)' % ('' if new else ' is there', count) if new or count else None


s.run(__doc__, plan)
