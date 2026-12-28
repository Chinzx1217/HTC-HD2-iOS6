"""test_card.py   card_sites.py on release-pack\\card\\ios6\\ROOTFS.HFS, only read: every change lies in memory (rp.Overlay), no file is written.
plain -> on; again = nothing; with a Bookmarks.db -> bookmarks; again = nothing; only the named files may differ; a real card without IOS_RUN.json is refused."""
import ctypes
import os
import runpy
import sys
import tempfile

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
S = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, S)
sys.argv = ['test', 'memory only']
import card_sites as t  # noqa: E402

s, good = t.s, True
IMAGE = t.web.W + r'\release-pack\card\ios6\ROOTFS.HFS'
MAY = {'leo-tls.dylib', 'SearchEngines.plist', 'com.apple.mobilesafari.plist', 'Bookmarks.db'}
layer, _ = s.rp.open_target(IMAGE, None, False)


def step(name, plan, args, want):
    """want: must there be something to do"""
    global layer, good
    c = s.Grow(layer)
    before = {k: r['raw'] for k, r in c.v.records().items()}
    say = plan(c, args)
    other = []
    if say:
        c.finish()
        s.check(c, c.plan())
        layer = s.rp.Overlay(layer, [(at, bytes(b)) for at, b in c.fresh + c.writes])
        v = s.Grow(layer).v
        now = {k: r['raw'] for k, r in v.records().items()}
        other = [k for k in set(before) | set(now) if now.get(k) != before.get(k) and k[1] not in MAY and k[1]]
    ok = bool(say) == want
    good &= ok
    print('OK   ' if ok else 'WRONG', name, '|', say or 'nothing to do', '| other records:', [k[1] for k in other][:6])
    return s.Grow(layer).v


put_db = None
keep = s.run
s.run = lambda doc, plan, words=(): globals().__setitem__('put_db', plan)
runpy.run_path(S + r'\test\put_db.py')
s.run = keep
step('without the library', t.plan, ['--no-repair'], True)
u = os.path.join(tempfile.mkdtemp(prefix='sites'), 'u')          # only wayback's small folder
os.environ['HD2_UNDO'] = u
first = s.Grow(layer).v.read_file(t.web.TLS)
step('all, no Bookmarks.db', t.plan, ['--write'], True)
step('again', t.plan, [], False)
step('Safari makes Bookmarks.db', put_db, [], True)
v = step('bookmarks', t.plan, [], True)
step('again', t.plan, [], False)
for path, mode in ((t.web.TLS, 0o100755), (t.web.HOME + '/Safari/SearchEngines.plist', 0o100644), (t.web.HOME + '/Preferences/com.apple.mobilesafari.plist', 0o100600), (t.BOOK, 0o100644)):
    p = v.perms(v.lookup(path))
    print('    ', path, len(v.read_file(path)), p['uid'], p['gid'], oct(p['mode']))
    good &= p['mode'] == mode
lib = open(S + r'\out\leo-tls.dylib', 'rb').read()
good &= v.read_file(t.web.TLS) == lib
import sqlite3  # noqa: E402
q = sqlite3.connect(':memory:')
q.deserialize(v.read_file(t.BOOK))
print('     top:', q.execute('SELECT title FROM bookmarks WHERE parent = 0 AND id != 0 ORDER BY order_index').fetchall(), 'in the folder:',
      q.execute("SELECT count(*) FROM bookmarks WHERE parent = (SELECT id FROM bookmarks WHERE title IN ('Sites That Work', '\u53ef\u4ee5\u7528\u7684\u7f51\u7ad9'))").fetchone())
os.environ['HD2_OLD'] = u + '.old'
v2 = step('--old', t.plan, ['--old'], True)
good &= v2.read_file(t.web.TLS) == first and v2.read_file(t.BOOK) == v.read_file(t.BOOK)
step('--old again', t.plan, ['--old'], False)
step('on again', t.plan, [], True)
for n in os.listdir(u + '.old'):
    os.remove(os.path.join(u + '.old', n))
os.rmdir(u + '.old')
os.rmdir(os.path.dirname(u))
if not os.path.exists(S + r'\IOS_RUN.json'):
    sys.argv = ['test', 'G:']
    layer, _ = s.rp.open_target(IMAGE, None, False)
    try:
        t.plan(s.Grow(layer), [])
        good = False
        print('WRONG a real card was not refused')
    except SystemExit as e:
        print('OK    real card:', str(e)[:110])
    print('OK    real card without the library:', t.plan(s.Grow(layer), ['--no-repair']))
print('ALL OK' if good else 'NOT OK')
