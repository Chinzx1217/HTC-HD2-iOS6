"""card_icon_cache.py TARGET [--write]   28 Dec 2026: the home screen shows an old icon of an app whose icon we changed.
iOS keeps each finished icon in Library/Caches/com.apple.IconsCache under <app>_<name of the picture file>, without a date (MobileCoreServices, read in the
image), so new contents under the same name are not noticed. This step takes the stored icons of the apps in APPS out; iOS makes them again when it needs them.
Nothing else is changed. It also says what lies on the card: which Maps, whose icon it has, what is stored.
With HD2DATA.BIN:  cell\\calls\\card\\into_storage.py run maps\\next\\tools\\card_icon_cache.py TARGET [--write]   (HD2_UNDO=FILE, a new file)."""
import hashlib
import os
import plistlib
import sys

sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path[:0] = [W + r'\wifi-panel\tools', W + r'\music']
import rootfs_patch as rp  # noqa: E402
sys.path.append(W + r'\pctool\src')
import hfs_edit  # noqa: E402

CACHES = '/private/var/mobile/Library/Caches'
ICONS = CACHES + '/com.apple.IconsCache'
APPS = ('org.htcleo.maps', 'org.htcleo.youtube', 'org.htcleo.radio', 'com.apple.weather', 'com.apple.mobileipod')
MAPS = {'6f0be130ca7bb791': '1.2, with the page corner', '05fd7ff0c01a19d4': '1.1', '265aa9fa46b007b3': '1.0'}
OUR_DRAWING = 5499                                      # bytes of our old Icon.png, the red pin


def stop(text):
    sys.exit('STOP: %s; nothing written' % text)


def sha(b):
    return hashlib.sha256(b).hexdigest()


def names(v, folder):
    try:
        return v.listdir(folder)
    except FileNotFoundError:
        return []


def report(v):
    app = '/Applications/HD2Maps.app/'
    try:
        h = sha(v.read_file(app + 'HD2Maps'))[:16]
        print('Maps on the card: %s (%s)' % (h, MAPS.get(h, 'NOT KNOWN')))
        icon = v.read_file(app + 'Icon.png')
        apple = v.read_file('/Applications/Maps.app/Icon.png')
        print("its Icon.png: %s" % ("Apple's own, 280 sign and route" if icon == apple else 'OUR OLD DRAWING with the red pin' if len(icon) == OUR_DRAWING else 'something else, %d bytes' % len(icon)))
        info = plistlib.loads(v.read_file(app + 'Info.plist'))
        print('its Info.plist: icon files %s, prerendered %s' % (info.get('CFBundleIconFiles'), info.get('UIPrerenderedIcon')))
    except FileNotFoundError as e:
        print('not on this card:', e)
    print('caches:', ', '.join(sorted(r['name'] for r in names(v, CACHES))) or 'none')


def stored(v):
    """paths of the stored icons of APPS, and nothing else"""
    return sorted(ICONS + '/' + r['name'] for r in names(v, ICONS) if r['type'] == 2 and any(r['name'].startswith(a + '_') for a in APPS))


def plan(f):
    c = hfs_edit.Changes(f)
    report(c.v)
    every, out = names(c.v, ICONS), stored(c.v)
    print('stored icons: %d, of the apps in question: %d' % (len(every), len(out)))
    for p in out:
        print('   out: %s, %d bytes' % (p.rsplit('/', 1)[1], c.v.data_fork(c.v.lookup(p)).size))
        c.delete(p)
    if not out:
        return None
    c.finish()
    hfs_edit.check(c, c.plan())
    return c


def main():
    args = sys.argv[1:]
    if not args or args[0].startswith('-') or set(args[1:]) - {'--write'}:
        sys.exit(__doc__)
    disk, write = args[0].rstrip('\\'), '--write' in args
    if len(disk) == 2:
        if not os.path.isfile(disk + r'\XNUNEW\zImage'):
            stop('this is not the HD2 card')
        if os.path.exists(disk + r'\ios6\HD2DATA.BIN'):
            stop('HD2DATA.BIN is there: use cell\\calls\\card\\into_storage.py with this script')
        disk += r'\ios6\ROOTFS.HFS'
    elif not disk.upper().endswith('.HFS') or write and '\\RUN55\\' in os.path.abspath(disk).upper():
        stop('TARGET is a drive or a ROOTFS.HFS, not in RUN55')
    f, _ = rp.open_target(disk, None, False)
    try:
        c = plan(f)
    except (hfs_edit.Refused, FileNotFoundError) as e:
        stop(e)
    finally:
        f.close()
    if c is None:
        print('nothing to take out')
        return
    print('PLAN OK: %d stored icons out, %d writes' % (len(c.gone), len(c.writes)))
    if not write:
        return
    g, _ = rp.open_target(disk, None, True)
    for at, b in c.fresh + c.writes:
        g.seek(at)
        g.write(b)
    g.flush()
    os.fsync(g.fileno())
    g.close()
    f, _ = rp.open_target(disk, None, False)
    for at, b in c.fresh + c.writes:
        f.seek(at)
        assert f.read(len(b)) == b, 'READ BACK DIFFERS at %d' % at
    left = stored(hfs_edit.hfs.Volume(f))
    f.close()
    assert not left, left
    print('WRITTEN AND READ BACK OK')


if __name__ == '__main__':
    main()
