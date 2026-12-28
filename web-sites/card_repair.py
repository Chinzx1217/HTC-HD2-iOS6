"""card_repair.py TARGET [--write]   Safari: page repairs, reading mode and 28 more public roots. After card_web.py; through cell\\calls\\card\\into_storage.py.
  /usr/lib/leo-tls.dylib                      our TLS library, now also with the repairs (kernel boot argument leo_tls=1, as today)
  .../Library/Safari/Bookmarks.db             a bookmark "Reading Mode", in the phone's language
Off without taking it away: LeoWebRepairOff = YES in com.apple.mobilesafari.plist. Without --write: plan and check only."""
import json
import os
import sys

sys.dont_write_bytecode = True
S = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.dirname(S) + r'\cell\calls\ios', S]
import steps as s  # noqa: E402
import web_data as d  # noqa: E402

HOME = '/private/var/mobile/Library'
TLS, BOOK = '/usr/lib/leo-tls.dylib', HOME + '/Safari/Bookmarks.db'
WAS = ('301abf60bdbca5f1', 'aa5924588a1d12ca', 'fce19aa37d1c6097')          # web-speed's (on the phone), the first one, the one with the roots only


def plan(c, _args):
    def read(path):
        return c.v.read_file(path) if c.look(path) else None
    done = []
    with open(S + r'\out\leo-tls.dylib', 'rb') as f:
        lib = f.read()
    with open(S + r'\TESTED-REPAIR.json') as f:
        if s.sha(lib) != json.load(f)['leo-tls.dylib']:
            s.stop('out\\leo-tls.dylib is not the file that was tested')
    now = read(TLS)
    if now is None:
        s.stop('no leo-tls.dylib on this card')
    if now != lib:
        if s.sha(now)[:16] not in WAS:
            s.stop('another leo-tls.dylib is on the card: ' + s.sha(now)[:8].upper())
        c.put(TLS, lib)
        done.append('leo-tls %s becomes %s' % (s.sha(now)[:8].upper(), s.sha(lib)[:8].upper()))
    old = read(BOOK)
    if not old or read(BOOK + '-journal') or read(BOOK + '-wal'):
        print('NOTE: Bookmarks.db is not there or still in use, so no Reading Mode bookmark this time')
    else:
        try:
            new = d.bookmarks(old, d.language(read(HOME + '/Preferences/.GlobalPreferences.plist')), True)
        except ValueError as e:
            s.stop(e)
        if new != old:
            c.put(BOOK, new)
            done.append('bookmark Reading Mode')
    return ', '.join(done) or None


if __name__ == '__main__':
    s.run(__doc__, plan)
