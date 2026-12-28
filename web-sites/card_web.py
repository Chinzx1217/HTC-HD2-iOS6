"""card_web.py TARGET [--write] [--tls] [--no-bookmarks]   Safari: search engines that answer, the bookmarks folder "Sites That Work"; --tls: newer public roots, page repairs and the reading mode.
  /usr/lib/leo-tls.dylib   only with --tls                      our TLS library with 28 more public roots and the page repairs (kernel boot argument leo_tls=1, as today)
  /private/var/mobile/Library/Safari/SearchEngines.plist        the list for Safari and for Settings > Safari > Search Engine, DuckDuckGo first
  .../Library/Preferences/com.apple.mobilesafari.plist          DuckDuckGo chosen (first run only); Apple's old list of 2016 is not fetched over ours
  .../Library/Safari/Bookmarks.db                               the folder, in the phone's language. The file is made by Safari's first start.
Through cell\\calls\\card\\into_storage.py when HD2DATA.BIN is there. Without --write: plan and check only."""
import json
import os
import sys

sys.dont_write_bytecode = True
S = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(S)
sys.path[:0] = [W + r'\cell\calls\ios', S]
import steps as s  # noqa: E402
import web_data as d  # noqa: E402

HOME = '/private/var/mobile/Library'
TLS, WAS = '/usr/lib/leo-tls.dylib', ('301abf60bdbca5f1', 'aa5924588a1d12ca')          # web-speed's (on the phone) and the first one


def read(c, path):
    return c.v.read_file(path) if c.look(path) else None


def plan(c, args):
    done, new = [], {}

    def put(path, data, uid, gid, mode, word):
        if read(c, path) == data:
            return
        if c.look(path):
            c.put(path, data)
        else:
            c.file(path, data, uid, gid, mode)
        new[path] = data
        done.append(word)
    if '--tls' in args:
        with open(S + r'\out\leo-tls.dylib', 'rb') as f:
            lib = f.read()
        with open(S + r'\TESTED.json') as f:
            if s.sha(lib) != json.load(f)['leo-tls.dylib']:
                s.stop('out\\leo-tls.dylib is not the file that was tested')
        now = read(c, TLS)
        if now is not None and now != lib and s.sha(now)[:16] not in WAS:
            s.stop('another leo-tls.dylib is on the card: ' + s.sha(now)[:8].upper())
        put(TLS, lib, 0, 0, 0o644, 'leo-tls %s becomes %s' % (s.sha(now)[:8].upper() if now else 'none', s.sha(lib)[:8].upper()))
    if not c.look(HOME + '/Safari'):
        s.stop('no folder Library/Safari')
    put(HOME + '/Safari/SearchEngines.plist', d.engines(), 501, 501, 0o644, 'search engines')
    pref = HOME + '/Preferences/com.apple.mobilesafari.plist'
    put(pref, d.settings(read(c, pref)), 501, 501, 0o600, 'DuckDuckGo chosen')
    if '--no-bookmarks' not in args:
        path = HOME + '/Safari/Bookmarks.db'
        old = read(c, path)
        if not old:
            print('NOTE: no Bookmarks.db yet, so no bookmarks folder this time. Open Safari once on the phone, then run this again')
            return ', '.join(done) or None
        for end in ('-journal', '-wal'):
            if read(c, path + end):
                s.stop('Safari has not finished with Bookmarks.db (%s): restart the phone first' % end)
        try:
            put(path, d.bookmarks(old, d.language(read(c, HOME + '/Preferences/.GlobalPreferences.plist')), '--tls' in args), 501, 501, 0o644, 'bookmarks folder')
        except ValueError as e:
            s.stop(e)
    return ', '.join(done) or None


if __name__ == '__main__':
    s.run(__doc__, plan, ('--tls', '--no-bookmarks'))
