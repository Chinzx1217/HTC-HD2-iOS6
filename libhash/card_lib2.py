"""card_lib2.py TARGET [--off] [--write]   home1228's library 2E39261C as a NEW file /usr/lib/leo-search2.dylib, nothing else.
Needs a kernel with lib2.py and this library in its table; any other kernel leaves the file alone. /usr/lib/leo-search.dylib stays untouched:
SpringBoard gets it whenever the new one is missing, wrong, or ended three times within a minute.
--off makes the file a short text that the kernel does not take (also after the phone has written; into_storage.py undo only works before that).
A later library: set HD2_LIB2=FILE and HD2_LIB2_SHA=its whole SHA-256; it takes the place of 2E39261C (or of nothing) on the card.
With HD2DATA.BIN: HD2_UNDO=FILE, cell\\calls\\card\\into_storage.py run card_lib2.py TARGET [--write]."""
import os
import sys

sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path[:0] = [W + r'\cell\calls\ios', W + r'\music']
import steps as s  # noqa: E402

FILE = '/usr/lib/leo-search2.dylib'
OLD = '/usr/lib/leo-search.dylib'
NEW, SHA = W + r'\home1228\out\leo-search.dylib', '2e39261c86c15572abacd553e73d3bfe41c4272a4cdecf289cfc07b7c4e6e835'
FIRST = SHA
if os.environ.get('HD2_LIB2'):
    NEW, SHA = os.environ['HD2_LIB2'], os.environ['HD2_LIB2_SHA'].lower()
OFF = b'switched off by card_lib2.py --off\n'


def plan(c, args):
    with open(NEW, 'rb') as f:
        new = f.read()
    if s.sha(new) != SHA:
        s.stop(NEW + ' is not the tested file')
    if not c.look(OLD):
        s.stop('the old library is not on this card, there would be nothing to fall back to')
    have = c.v.read_file(FILE) if c.look(FILE) else None
    if have not in (None, new, OFF) and s.sha(have) != FIRST:
        s.stop('%s on this card is one I do not know (%s)' % (FILE, s.sha(have)[:16]))
    want = OFF if '--off' in args else new
    if have == want or (have is None and want == OFF):
        return None
    if have is None:
        c.file(FILE, want, 0, 0, 0o755)
    else:
        c.put(FILE, want)
    return '%s %s; the old library stays (%s)' % (FILE, 'off' if want == OFF else SHA[:8].upper(), s.sha(c.v.read_file(OLD))[:8].upper())


if __name__ == '__main__':
    s.run(__doc__, plan, ('--off',))
