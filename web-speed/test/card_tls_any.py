"""Test card only: show or replace /usr/lib/leo-tls.dylib in an image (used by emu.py, in memory)."""
import hashlib
import sys

from grow import Grow, check
from hfs_add import rp

FILE, MODEL = '/usr/lib/leo-tls.dylib', '/usr/lib/leo-back.dylib'


def show(raw):
    f, _ = rp.open_target(raw, 'ios6/ROOTFS.HFS', False)
    c = Grow(f)
    for p in (FILE, MODEL, '/System/Library/LaunchDaemons/com.apple.certui.relay.plist'):
        try:
            d = c.v.read_file(p)
            print(p, len(d), hashlib.sha256(d).hexdigest()[:12])
        except (KeyError, FileNotFoundError):
            print(p, 'is not there')
    f.close()


def put(raw, lib):
    data = open(lib, 'rb').read()
    f, _ = rp.open_target(raw, 'ios6/ROOTFS.HFS', False)
    c = Grow(f)
    p = c.v.perms(c.v.lookup(MODEL))
    try:
        c.v.read_file(FILE)
        c.put(FILE, data)
    except (KeyError, FileNotFoundError):
        c.file(FILE, data, p['uid'], p['gid'], p['mode'] & 0o7777)
    c.finish()
    check(c, c.plan())
    f.close()
    g, _ = rp.open_target(raw, 'ios6/ROOTFS.HFS', True)
    c.commit(g)
    g.close()
    sys.stdout.flush()
