"""card_wifi_page.py TARGET [--old] [--write]   only the program of the Wi-Fi page (28 December, noon): it searches less often.
HD2WiFiSettings A03726B6 -> 3FE8743A, one file; no kernel, no boot word. Through cell\\calls\\card\\into_storage.py. Without --write: plan and check only.
--old: the version of before again (music\\ios6\\tools\\wayback.py)."""
import os
import sys

sys.dont_write_bytecode = True
S = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(S)
sys.path[:0] = [W + r'\cell\calls\ios', W + r'\music\ios6\tools', S]
import steps as s  # noqa: E402
import wayback  # noqa: E402
import card_wifi  # noqa: E402

FILE = card_wifi.BUNDLE + 'HD2WiFiSettings'
OLD, NEW = 'a03726b6bb05fb16', '3fe8743a1929987d8390c7a7ceb9e74a2ee08315f983837cdce0f037e56e36b7'


def plan(c, args):
    now = c.v.read_file(FILE)
    have = s.sha(now)
    if '--old' in args:
        if have not in (NEW,) and have[:16] != OLD:
            s.stop('the page on this card is one I do not know')
        return wayback.back(c, [FILE], {FILE: [OLD]}, s.stop)
    if have == NEW:
        return None
    if have[:16] != OLD:
        s.stop('the page on the card is %s, this was made over %s' % (have[:8].upper(), OLD[:8].upper()))
    with open(S + r'\out\page2\HD2WiFiSettings', 'rb') as f:
        new = f.read()
    if s.sha(new) != NEW:
        s.stop('out\\page2 is not the file of this step')
    wayback.keep(c, args, [FILE])
    c.put(FILE, new)
    return 'HD2WiFiSettings %s -> %s' % (have[:8].upper(), NEW[:8].upper())


if __name__ == '__main__':
    s.run(__doc__, plan, ('--old',))