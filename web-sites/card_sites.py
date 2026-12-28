"""card_sites.py TARGET [--write] [--no-repair] [--no-bookmarks] [--old]   the one step for Safari, in place of card_web.py and card_repair.py:
  search engines that answer (DuckDuckGo first), the bookmarks folder "Sites That Work", and
  /usr/lib/leo-tls.dylib with 28 more public roots, the page repairs for the sites in tools\\pack_js.py and the reading mode (bookmark "Reading Mode").
--no-repair      without leo-tls.dylib and without the bookmark "Reading Mode": only Safari's own data files
A real card gets the library only when home has noted in IOS_RUN.json, here, that this very file ran in iOS (cell\\calls\\ios\\iosrun.py).
Bookmarks.db is made by Safari's first start; without it that part is left out, and the step can be run again later.
--old            at any time: leo-tls.dylib of before again, from HD2_OLD=... (the folder HD2_UNDO + ".old" that --write made); search engines and bookmarks stay,
                 they are only data and the owner may have changed them. music\\ios6\\tools\\wayback.py
Way back while the phone has not run since: into_storage.py undo. The repairs alone: LeoWebRepairOff = YES in com.apple.mobilesafari.plist.
Through cell\\calls\\card\\into_storage.py when HD2DATA.BIN is there. Without --write: plan and check only."""
import os
import sys

sys.dont_write_bytecode = True
S = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.dirname(S) + r'\cell\calls\ios', os.path.dirname(S) + r'\music\ios6\tools', S]
import card_web as web  # noqa: E402
import iosrun  # noqa: E402
import wayback  # noqa: E402

s, d = web.s, web.d
WAS = web.WAS + ('fce19aa37d1c6097', '53974c45')          # web-speed's, the first one, roots only, the repair before the list
BOOK = web.HOME + '/Safari/Bookmarks.db'


def plan(c, args):
    done, repair = [], '--no-repair' not in args
    if '--old' in args:
        if not os.environ.get('HD2_OLD'):
            s.stop('--old needs HD2_OLD=the folder with the file of before')
        return wayback.back(c, [web.TLS], {web.TLS: WAS}, s.stop)
    if repair:
        with open(S + r'\out\leo-tls.dylib', 'rb') as f:
            lib = f.read()
        now = web.read(c, web.TLS)
        if now is None:
            s.stop('no leo-tls.dylib on this card')
        if now != lib:
            iosrun.need(s, S + r'\IOS_RUN.json', {'leo-tls.dylib': s.sha(lib)})
            if not s.sha(now).startswith(WAS):
                s.stop('another leo-tls.dylib is on the card: ' + s.sha(now)[:8].upper())
            wayback.keep(c, args, [web.TLS])
            c.put(web.TLS, lib)
            done.append('leo-tls %s becomes %s' % (s.sha(now)[:8].upper(), s.sha(lib)[:8].upper()))
    say = web.plan(c, ['--no-bookmarks'])
    if say:
        done.append(say)
    if '--no-bookmarks' not in args:
        old = web.read(c, BOOK)
        if not old:
            print('NOTE: no Bookmarks.db yet, so no bookmarks this time. Open Safari once on the phone, then run this again')
        else:
            for end in ('-journal', '-wal'):
                if web.read(c, BOOK + end):
                    s.stop('Safari has not finished with Bookmarks.db (%s): restart the phone first' % end)
            try:
                new = d.bookmarks(old, d.language(web.read(c, web.HOME + '/Preferences/.GlobalPreferences.plist')), repair)
            except ValueError as e:
                s.stop(e)
            if new != old:
                c.put(BOOK, new)
                done.append('bookmarks')
    return ', '.join(done) or None


if __name__ == '__main__':
    s.run(__doc__, plan, ('--no-repair', '--no-bookmarks', '--old'))
