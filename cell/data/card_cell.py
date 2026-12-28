"""card_cell.py TARGET [--old] [--write]   leo-cell of cell\\data\\out8 (sends no order about 2G / 3G) over the one of card_data.py. One file, nothing else; the daemon stays.
--old with HD2_OLD=FOLDER: exactly the file that this step replaced (kept at the writing in HD2_UNDO + ".old"), also after the phone has run.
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

CELL = '/usr/sbin/leo-cell'


def load(path):
    with open(path, encoding='utf-8') as f:
        return json.load(f)


def plan(c, args):
    tested = load(S + r'\out8\TESTED.json')                       # new, was: name -> sha256, [sha256]
    files = {CELL: (S + r'\out8\leo-cell', tested['new']['leo-cell'], tested['was']['leo-cell'])}
    if '--old' not in args:
        iosrun.need(s, S + r'\out8\IOS_RUN.json', tested['new'])
    say, todo = [], {}
    for path, (here, new_hash, was) in files.items():
        with open(here, 'rb') as f:
            new = f.read()
        if s.sha(new) != new_hash:
            s.stop(os.path.basename(here) + ' is not the file that was tested')
        if not c.look(path):
            s.stop(path + ' is not on this card')
        now = c.v.read_file(path)
        if now == new:
            continue
        if s.sha(now) not in was:
            s.stop('%s on the card is %s, this was made over %s' % (path, s.sha(now)[:8].upper(), ' or '.join(x[:8].upper() for x in was)))
        todo[path] = new
        say.append('%s %s -> %s' % (os.path.basename(path), s.sha(now)[:8].upper(), new_hash[:8].upper()))
    if '--old' in args:                                      # every file on the card is known here: the new one or one of those before
        if not os.environ.get('HD2_OLD'):
            s.stop('--old needs HD2_OLD=FOLDER, the files kept when this step was written (HD2_UNDO + ".old")')
        return wayback.back(c, list(files), {path: tuple(was) for path, (_here, _new, was) in files.items()}, s.stop)
    wayback.keep(c, args, list(todo))
    for path, new in todo.items():
        c.put(path, new)
    return ', '.join(say) or None


if __name__ == '__main__':
    s.run(__doc__, plan, ('--old',))
