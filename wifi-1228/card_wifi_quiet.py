"""card_wifi_quiet.py TARGET [--old] [--write]   fewer searches while Wi-Fi is joined, two files, no kernel, no boot word (29 December):
HD2WiFiSettings   A03726B6 or 3FE8743A -> the Wi-Fi page searches once when it opens, then every five minutes (before: one after the other, or every minute)
leo-wifiloc.dylib D39D313A             -> Wi-Fi Location: at most one search a minute (before: every 15 seconds)
The new hashes stand in quiet\\BUILT.json. Through cell\\calls\\card\\into_storage.py. Without --write: plan and check only.
--old: the files of before again, from HD2_OLD=... (the folder that --write made); music\\ios6\\tools\\wayback.py."""
import json
import os
import sys

sys.dont_write_bytecode = True
S = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(S)
sys.path[:0] = [W + r'\cell\calls\ios', W + r'\music\ios6\tools', S]
import steps as s  # noqa: E402
import wayback  # noqa: E402
import card_wifi  # noqa: E402

PAGE, LIB = card_wifi.BUNDLE + 'HD2WiFiSettings', '/usr/lib/leo-wifiloc.dylib'
OLD = {PAGE: ['a03726b6bb05fb16', '3fe8743a1929987d'], LIB: ['d39d313a7ae14dcd']}
MADE = {PAGE: S + r'\out\page3\HD2WiFiSettings', LIB: W + r'\gps\assist\out\leo-wifiloc-next.dylib'}


def plan(c, args):
    with open(S + r'\quiet\BUILT.json') as f:
        built = json.load(f)
    if '--old' in args:
        if not os.environ.get('HD2_OLD'):
            s.stop('--old needs HD2_OLD=the folder with the files of before')
        for p in OLD:
            if s.sha(c.v.read_file(p)) != built[os.path.basename(p)]:
                s.stop('%s on this card is not from this step' % p)
        return wayback.back(c, list(OLD), OLD, s.stop)
    todo, say = {}, []
    for p, known in OLD.items():
        if not c.look(p):
            s.stop(p + ' is not on this card')
        have, name = s.sha(c.v.read_file(p)), os.path.basename(p)
        if have == built[name]:
            continue
        if have[:16] not in known:
            s.stop('%s on the card is %s, which I do not know' % (name, have[:8].upper()))
        with open(MADE[p], 'rb') as f:
            todo[p] = f.read()
        if s.sha(todo[p]) != built[name]:
            s.stop('%s is not the file of BUILT.json' % MADE[p])
        say.append('%s %s -> %s' % (name, have[:8].upper(), built[name][:8].upper()))
    if not todo:
        return None
    wayback.keep(c, args, list(todo))
    for p, b in todo.items():
        c.put(p, b)
    return ', '.join(say)


if __name__ == '__main__':
    s.run(__doc__, plan, ('--old',))
