r"""card_sim.py TARGET [--old] [--write]  the SIM start of 28 December: leo-cell and the common leo-wifi-dhcp (status bar + the Wi-Fi helper's part).
Two files, nothing else; the page HTC HD2 has its own steps (cydia\apn-carriers\card_page2.py, card_page3.py). They work with every kernel; the SIM starts by itself only with the kernel that has cell\auto\v2\apply.py and leo_modem2=2.
If wifi-1228\card_wifi.py is used too: that one FIRST, then this one (this daemon has both parts).
--old with HD2_OLD=FOLDER: exactly the files that this step replaced (kept at the writing in HD2_UNDO + ".old"), also after the phone has run.
Through cell\calls\card\into_storage.py; without --write: plan and check only."""
import json
import os
import sys

sys.dont_write_bytecode = True
S = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(os.path.dirname(S)))
sys.path[:0] = [W + r'\cell\calls\ios', W + r'\music\ios6\tools']
import steps as s  # noqa: E402
import wayback  # noqa: E402

CELL = '/usr/sbin/leo-cell'


def load(path):
    with open(path, encoding='utf-8') as f:
        return json.load(f)


def plan(c, args):
    tested = load(S + r'\TESTED.json')                       # new, was: name -> sha256, [sha256]
    files = {s.DAEMON: (S + r'\out\daemon\leo-wifi-dhcp', tested['new']['leo-wifi-dhcp'], tested['was']['leo-wifi-dhcp']),
             CELL: (S + r'\out\leo-cell', tested['new']['leo-cell'], tested['was']['leo-cell'])}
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
