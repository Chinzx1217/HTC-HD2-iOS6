"""peek2.py   what the repair stands on: ftp-proxy job, launchproxy, users, global preferences, pictures, city list (read only)"""
import ctypes
import hashlib
import plistlib
import re
import sys
from pathlib import Path

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
W = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(W / 'tools'))
import cachesym as cs  # noqa: E402

v = cs.vol
root = plistlib.loads(cs.fork.read(0x13ea8, 82263))
for n in ('com.apple.ftp-proxy-embedded.plist', 'com.apple.mDNSResponder.plist'):
    print(n, root['LaunchDaemons']['/System/Library/LaunchDaemons/' + n])
for p in ('/System/Library/LaunchDaemons.disabled/com.apple.ftp-proxy-embedded.plist', '/usr/libexec/ftp-proxy', '/usr/libexec/launchproxy',
          '/Library/Preferences/.GlobalPreferences.plist', '/usr/sbin/mDNSResponder', '/private/etc/passwd',
          '/private/var/mobile/Library/Preferences/.GlobalPreferences.plist'):
    try:
        r = v.lookup(p)
    except (FileNotFoundError, NotADirectoryError):
        print('NOT THERE', p)
        continue
    d, q = v.data_fork(r).read(), v.perms(r)
    print(p, len(d), 'blocks', v.data_fork(r).blocks, q['uid'], q['gid'], oct(q['mode']), hashlib.sha256(d).hexdigest()[:16])
    if p.endswith('.plist'):
        print('   ', plistlib.loads(d))
    if p.endswith('passwd'):
        print(d.decode())
print('Preferences:', [x['name'] if isinstance(x, dict) else x for x in v.listdir('/Library/Preferences')])
by = {r['cnid']: r for r in v.records().values()}


def path(r):
    out = []
    while r and r['cnid'] != 2:
        out.append(r['name'])
        r = by.get(r['parent'])
    return '/' + '/'.join(reversed(out))


OUT = Path(__file__).resolve().parent / 'root'
for r in by.values():
    p = path(r)
    if r['type'] == 2 and re.search(r'(yahoo|TwoButton|twc)[^/]*\.png$|/AppSupport\.framework/[^/]*$|/Weather\.app/[^/]*(plist|strings|Weather)$|/WeatherNotifications\.bundle/[^/]*$', p, re.I):
        d = v.data_fork(r).read()
        print(len(d), p)
        q = OUT / p[1:]
        q.parent.mkdir(parents=True, exist_ok=True)
        q.write_bytes(d)
