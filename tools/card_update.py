"""card_update.py TARGET [--write]   TARGET = the mounted card like G:, or the emulator's card image.
Puts the current small changes into ios6\\ROOTFS.HFS in place, checks every old byte, reads back:
  leo-wifi-dhcp (icon, clock, certificates), time zone, wallpaper."""
import os
import plistlib
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, W + r'\wifi-panel\tools')
import hfs  # noqa: E402
import rootfs_patch as rp  # noqa: E402

ZONE = 'GMT'
WALL = '/Library/Wallpaper/iPhone/'
FILES = {'/usr/local/libexec/leo-wifi-dhcp': W + r'\wifi-panel\out\dhcpd3\leo-wifi-dhcp',
         WALL + '1292~iphone.png': W + r'\out\wallpaper\lock.png'}
LINKS = {'/private/var/db/timezone/localtime': '/usr/share/zoneinfo/' + ZONE,
         WALL + 'default.png': '1292~iphone.png'}
if os.path.isfile(W + r'\out\wallpaper\home.png'):
    FILES[WALL + '122~iphone.png'] = W + r'\out\wallpaper\home.png'

PREFS = '/private/var/mobile/Library/Preferences/com.apple.springboard.plist'

disk, write = sys.argv[1].rstrip('\\'), '--write' in sys.argv
if len(disk) == 2:
    if not os.path.isfile(disk + r'\XNUNEW\zImage'):
        sys.exit('this is not the HD2 card')
    where = (disk + r'\ios6\ROOTFS.HFS', None)
else:
    where = (disk, 'ios6/ROOTFS.HFS')
f, _ = rp.open_target(*where, write)
v = hfs.Volume(f)
want = {p: open(l, 'rb').read() for p, l in FILES.items()}
want.update({p: t.encode() for p, t in LINKS.items()})
prefs = plistlib.loads(v.read_file(PREFS))
prefs.pop('SBUseUniqueHomeScreenWallpaper', None)
want[PREFS] = plistlib.dumps(prefs, fmt=plistlib.FMT_BINARY)
jobs = []
for path, new in want.items():
    rec, old = v.lookup(path), v.read_file(path)
    raw, fork = rec['raw'], v.data_fork(rec)
    room = fork.blocks * v.bs
    assert len(new) <= room, (path, len(new), room)
    assert int.from_bytes(raw[88:96], 'big') == len(old)
    size_at = v.catalog_image_offset(rec['catalog_pos'] + 88)
    f.seek(size_at)
    assert f.read(8) == raw[88:96], path
    ext = [(int.from_bytes(raw[104 + 8 * i:108 + 8 * i], 'big'), int.from_bytes(raw[108 + 8 * i:112 + 8 * i], 'big')) for i in range(8)]
    ext = [e for e in ext if e[1]]
    assert sum(n for _s, n in ext) == fork.blocks, (path, 'more than 8 extents')
    f.seek(ext[0][0] * v.bs)
    assert f.read(min(len(old), 64)) == old[:64]
    print('%-46s %7d -> %7d of %7d %s' % (path[-46:], len(old), len(new), room, 'same' if old == new else ''))
    if old != new:
        jobs.append((new.ljust(room, b'\0'), ext, size_at, len(new)))
if write:
    for data, ext, size_at, size in jobs:
        at = 0
        for start, n in ext:
            f.seek(start * v.bs)
            f.write(data[at:at + n * v.bs])
            at += n * v.bs
        f.seek(size_at)
        f.write(size.to_bytes(8, 'big'))
    f.flush()
    f.close()
    f, _ = rp.open_target(*where, False)
    v = hfs.Volume(f)
    assert all(v.read_file(p) == new for p, new in want.items())
    print('WRITTEN AND READ BACK OK')
f.close()
