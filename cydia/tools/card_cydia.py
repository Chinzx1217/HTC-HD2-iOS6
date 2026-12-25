"""card_cydia.py TARGET [--write] [--base]     TARGET = the mounted card like G:, a card image, or a folder with ROOTFS.HFS (tests)
card_cydia.py TARGET --undo FILE            takes the installation out again, as long as the phone has not been started since
Puts Cydia 1.1.30 with dpkg, APT and the tools they need (dl\\debs, fetched by fetch.py) into the system, as installed packages.
It goes into the overlay HD2DATA.BIN (persist.py); ROOTFS.HFS is not written. With --base it goes into ROOTFS.HFS instead: then Cydia is there,
but what it installs is gone after a restart. Without --write: plan and complete check only.
Nothing that is there is replaced. No program of a package runs on this PC. The old bytes are kept in work\\out (undo)."""
import json
import os
import plistlib
import re
import struct
import sys
import zlib

T = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(T))
sys.path[:0] = [T, W + r'\wifi-panel\tools']
import debs  # noqa: E402
import hfs  # noqa: E402
import hfsedit  # noqa: E402
import persist  # noqa: E402

KEEP_FREE = 2048                                    # blocks (16 MB) that stay free
# Not copied: empty stand-ins that the package swaps for the phone's own programs during its installation
OWN_TOOLS = ['/sbin/' + a + b for a in ('fsck', 'fstyp', 'mount') for b in ('', '_hfs')] + ['/sbin/newfs_hfs', '/usr/sbin/nvram']
# Cydia's own first list names servers that are gone (modmyi, ultrasn0w). With CydiaVersion 1 it takes this one; apt.saurik.com it always adds itself.
BIGBOSS = 'http://apt.thebigboss.org/repofiles/cydia/'
SOURCES = {'CydiaVersion': 1, 'CydiaSources': {'deb:%s:stable' % BIGBOSS: {'Type': 'deb', 'URI': BIGBOSS, 'Distribution': 'stable', 'Sections': ['main']}}}
CACHE = '/private/var/mobile/Library/Caches/com.apple.mobile.installation.plist'
MACHINE, DARWIN, CF = ('iphone', '2.1'), '13.0.0', '793.00'

# Cydia's own startup script does two things: it notes the iOS version (only needed once) and it installs .deb files that were put into
# AutoInstall. The second is kept: so a package can come from the PC, without a network. Its log stays (the original throws it away).
# NOT RUNNING on this phone (seen in the emulator, 25 Dec): Apple's launchctl starts only jobs of its own cached list, unless a boot argument
# loosens that check, and we do not. The same goes for every background service that a package brings.
AUTO = '/var/root/Media/Cydia/AutoInstall'
STARTUP = {'Label': 'com.saurik.Cydia.Startup', 'RunAtLoad': True, 'Nice': 15, 'LowPriorityIO': True,
           'ProgramArguments': ['/bin/bash', '-c', '[[ -e /var/lib/cydia/firmware.ver ]] || exec /bin/bash /usr/libexec/cydia/startup; f=(' + AUTO + '/*.deb); '
                                '[[ -f ${f[0]} ]] || exit 0; export PATH=$PATH:/usr/sbin:/usr/bin:/sbin:/bin; dpkg -i "${f[@]}" >/var/log/cydia-autoinstall.log 2>&1; '
                                'echo "dpkg ended with $?" >>/var/log/cydia-autoinstall.log; rm -f "${f[@]}"; su -c uicache mobile']}


def stop(text):
    sys.exit('STOP: %s; nothing written' % text)


def pseudo(name, version, text, title=None):
    return ('Package: %s\nEssential: yes\nStatus: install ok installed\nPriority: required\nSection: System\nInstalled-Size: 0\nArchitecture: iphoneos-arm\n'
            'Version: %s\nDescription: %s\nMaintainer: Jay Freeman (saurik) <saurik@saurik.com>\nTag: role::cydia\n' % (name, version, text)) + ('Name: %s\n' % title if title else '')


def contents(ios):
    """[(path, kind d/f/l, uid, gid, mode, bytes or link)] in the order in which they are made"""
    out, seen, status = [], {}, []

    def put(path, kind, uid, gid, mode, data):
        if path in seen:
            if kind != 'd' or seen[path] != 'd':
                stop('two packages bring %s' % path)
            return
        seen[path] = kind
        out.append((path, kind, uid, gid, mode, data))
    order = ['base'] + [n for n in debs.names() if n != 'base']
    listed = json.load(open(debs.D + r'\debs.json'))
    if len(order) != len(listed) or 'cydia' not in order:
        stop('the packages are not complete, run fetch.py --write')
    for n in order:
        control, scripts, files = debs.package(n)
        assert re.search('^Package: %s$' % re.escape(n), control, re.M)
        paths, blobs = ['/.'], {}
        for m, b in files:
            path = '/' + m.name.lstrip('./').rstrip('/')
            if '..' in path.split('/') or not path.isascii():
                stop('%s has a path that leads elsewhere or a name with special letters' % n)
            if path == '/':
                continue
            paths.append(path)
            if path in OWN_TOOLS:
                assert n == 'firmware-sbin' and not m.size
                continue
            if m.isdir():
                put(path, 'd', m.uid, m.gid, m.mode & 0o7777, None)
            elif m.issym():
                put(path, 'l', m.uid, m.gid, 0o777, m.linkname)
            elif m.islnk():                                  # the same file under a second name: copied
                put(path, 'f', m.uid, m.gid, m.mode & 0o7777, blobs['/' + m.linkname.lstrip('./')])
            elif m.isfile():
                if path == '/usr/libexec/cydia/move.sh':     # moving folders away would break the kernel's list of sealed files
                    assert b.startswith(b'#!/bin/bash\n')
                    b = b.replace(b'#!/bin/bash\n', b'#!/bin/bash\n[[ -e /.cydia_no_stash ]] && return 0 2>/dev/null\n[[ -e /.cydia_no_stash ]] && exit 0\n', 1)
                elif path == '/Library/LaunchDaemons/com.saurik.Cydia.Startup.plist':
                    b = plistlib.dumps(STARTUP)              # see above
                blobs[path] = b
                put(path, 'f', m.uid, m.gid, m.mode & 0o7777, b)
            else:
                stop('%s has something other than files, folders and links: %s' % (n, path))
        status.append(control.strip('\n').replace('Package: %s\n' % n, 'Package: %s\nStatus: install ok installed\n' % n, 1) + '\n')
        out.append(('/var/lib/dpkg/info/%s.list' % n, 'f', 0, 0, 0o644, ('\n'.join(paths) + '\n').encode()))
        for s, b in scripts.items():
            if s != 'md5sums':
                out.append(('/var/lib/dpkg/info/%s.%s' % (n, s), 'f', 0, 0, 0o644 if s in ('triggers', 'conffiles') else 0o755, b))
    virtual = [('firmware', ios, 'almost impressive Apple frameworks', 'iOS Firmware'), ('cy+os.ios', ios, 'virtual operating system dependency'),
               ('cy+cpu.arm', '0', 'virtual CPU dependency'), ('cy+model.' + MACHINE[0], MACHINE[1], 'virtual model dependency'),
               ('cy+kernel.darwin', DARWIN, 'virtual kernel dependency'), ('cy+lib.corefoundation', CF, 'virtual corefoundation dependency')]
    for v in virtual:
        status.append(pseudo(*v))
        out.append(('/var/lib/dpkg/info/%s.list' % v[0], 'f', 0, 0, 0o644, b'/.\n'))
    for path, data in (('/var/lib/dpkg/status', '\n'.join(status) + '\n'), ('/var/lib/dpkg/available', ''), ('/var/lib/cydia/firmware.ver', '6\n'), ('/.cydia_no_stash', '')):
        out.append((path, 'f', 0, 0, 0o644, data.encode()))
    out.append(('/var/mobile/Library/Preferences/com.saurik.Cydia.plist', 'f', 501, 501, 0o600, plistlib.dumps(SOURCES)))
    out.append(('/User', 'l', 0, 80, 0o777, '/var/mobile'))
    # what Cydia's own installation program makes
    for path in ('/var/mobile/Library/Cydia', '/var/mobile/Library/Caches/com.saurik.Cydia', '/var/mobile/Library/Caches/com.saurik.Cydia/lists'):
        put(path, 'd', 501, 501, 0o755, None)
    folders = [x for x in out if x[1] == 'd']
    return sorted(folders, key=lambda x: x[0].count('/')) + [x for x in out if x[1] != 'd']


def build(vol):
    """(Edit, what should be there afterwards)"""
    edit, want = hfsedit.Edit(vol), []
    ios = plistlib.loads(vol.read_file('/System/Library/CoreServices/SystemVersion.plist'))['ProductVersion']
    if not ios.startswith('6.'):
        stop('this system is iOS %s' % ios)
    if edit.find('/Applications/Cydia.app')[0]:
        print('PLAN OK, already installed')
        sys.exit()

    def folder(path):
        rec, _real = edit.find(path)
        if rec is None:
            up, name = path.rsplit('/', 1)
            return edit.mkdir(folder(up) if up else 2, name, 0, 0, 0o755)
        if rec['type'] != 1:
            stop('%s is no folder on the phone' % path)
        return rec['cnid']
    for path, kind, uid, gid, mode, data in contents(ios):
        rec, real = edit.find(path)
        if rec is not None:
            if kind == 'd' and rec['type'] == 1:
                continue                                     # a folder the phone has stays as it is
            stop('%s is there already' % real)
        up, name = path.rsplit('/', 1)
        parent = folder(up) if up else 2
        if kind == 'd':
            edit.mkdir(parent, name, uid, gid, mode)
        elif kind == 'l':
            edit.symlink(parent, name, data, uid, gid)
        else:
            edit.add(parent, name, data, uid, gid, 0o100000 | mode)
        want.append((parent, name, kind, uid, gid, mode, data))
    if edit.find(CACHE)[0]:                                  # iOS writes its list of apps again when it is missing
        print('stored list of apps: %s' % ('removed, iOS makes it at the next start' if edit.remove(CACHE) else
                                           'COULD NOT be removed; the icon may stay away until uicache has run'))
    free = struct.unpack_from('>I', edit.vh, 48)[0]
    if free < KEEP_FREE:
        stop('%d blocks would stay free, %d must' % (free, KEEP_FREE))
    print('%d folders and files, %d MB; %d MB stay free; catalog: %d nodes free' % (len(want), sum(len(d) for _o, d in edit.data) >> 20, free * vol.bs >> 20, edit.tree.free))
    return edit, want


def verify(vol, before, gap, want):
    got = hfsedit.check(vol)
    assert got['free_in_bitmap'] - got['free_in_header'] == gap, (got, gap)
    recs = vol.records()
    for parent, name, kind, uid, gid, mode, data in want:
        r = recs[(parent, name)]
        p = vol.perms(r)
        assert (p['uid'], p['gid'], p['mode']) == (uid, gid, {'d': 0o40000, 'f': 0o100000, 'l': 0o120000}[kind] | mode), name
        if kind != 'd':
            assert vol.data_fork(r).read() == (data.encode() if kind == 'l' else data), name
    for k, r in before.items():                              # everything else as it was; folders may have more in them
        if k in recs:
            now = recs[k]['raw']
            assert now == r['raw'] or r['type'] == 1 and now[8:16] + now[20:84] == r['raw'][8:16] + r['raw'][20:84], k
        else:
            assert k[1] == CACHE.rsplit('/', 1)[1], k
    print('read completely: %d records, all contents right' % got['records'])


def main():
    a = sys.argv[1:]
    if not a or set(x for x in a[1:] if x.startswith('--')) - {'--write', '--base', '--undo'}:
        sys.exit(__doc__)
    write, place = '--write' in a, persist.Place(a[0])
    if '--undo' in a:
        return undo(place, a[a.index('--undo') + 1])
    if '--base' in a:
        if place.exists():
            stop('there is a HD2DATA.BIN: ROOTFS.HFS must not be changed any more')
        f = place.base()
    else:
        f = persist.open_view(a[0], write)
        if f is None:
            stop('no HD2DATA.BIN: what Cydia installs would be lost at every restart (persist.py create, or --base)')
    vol = hfs.Volume(f)
    if vol.sig != b'HX' or not vol.journal()[1]:
        stop('not the expected kind of volume')
    before, was = dict(vol.records()), hfsedit.check(vol)
    gap = was['free_in_bitmap'] - was['free_in_header']
    edit, want = build(vol)
    writes = edit.writes()
    if '--base' in a:
        import rootfs_patch as rp
        verify(hfs.Volume(Patched(f, writes)), before, gap, want)
        print('PLAN OK, %d writes' % len(writes))
        if not write:
            return
        f.close()
        if place.kind == 'image' and rp.qemu_running():
            stop('quit the emulator first')
        os.environ.setdefault('HD2_UNDO', W + r'\out\cydia-base.undo')
        f, _size = rp.open_target(place.t if place.kind == 'image' else place.dir + r'\ROOTFS.HFS', 'ios6/ROOTFS.HFS' if place.kind == 'image' else None, True)
        for o, d in writes:
            f.seek(o)
            f.write(d)
        f.flush()
        os.fsync(f.fileno())
        f.close()
        f = place.base()
    else:
        for o, d in writes:                                  # in memory until flush()
            f.seek(o)
            f.write(d)
        verify(hfs.Volume(f), before, gap, want)
        print('PLAN OK, %d pages for HD2DATA.BIN, %d are free there' % (len(f.new), f.s['slots'] - len(f.map) - f.s['pristine_count']))
        if not write:
            return
        name = os.environ.get('HD2_UNDO') or W + r'\out\cydia-%d.undo' % f.s['generation']
        old, new = b'', f.new
        f.new = {}
        for p in sorted(new):
            old += struct.pack('<I', p) + f.get(p)
        with open(name, 'xb') as u:
            u.write(b'HD2CYDU1' + f.s['nonce'] + struct.pack('<Q', f.s['generation'] + 1) + zlib.compress(old, 1))
            u.flush()
            os.fsync(u.fileno())
        f.new = new
        f.flush()
        f.close()
        print('undo file: %s' % name)
        f = persist.open_view(a[0])
    verify(hfs.Volume(f), before, gap, want)
    f.close()
    print('WRITTEN AND READ BACK OK')


class Patched:
    """a file with the planned writes laid over it, page by page"""

    def __init__(self, f, writes):
        self.f, self.p, self.pos = f, {}, 0
        for o, d in writes:
            done = 0
            while done < len(d):
                page, at = divmod(o + done, 4096)
                if page not in self.p:
                    f.seek(page * 4096)
                    self.p[page] = bytearray(f.read(4096))
                n = min(4096 - at, len(d) - done)
                self.p[page][at:at + n] = d[done:done + n]
                done += n

    def seek(self, pos):
        self.pos = pos

    def read(self, n):
        self.f.seek(self.pos)
        out = bytearray(self.f.read(n))
        for page in range(self.pos // 4096, (self.pos + len(out) - 1) // 4096 + 1) if out else ():
            if page in self.p:
                lo, hi = max(self.pos, page * 4096), min(self.pos + len(out), (page + 1) * 4096)
                out[lo - self.pos:hi - self.pos] = self.p[page][lo - page * 4096:hi - page * 4096]
        self.pos += len(out)
        return bytes(out)


def undo(place, name):
    data = open(name, 'rb').read()
    v = persist.View(place.base(), place.open(True), journal=False)
    if data[:8] != b'HD2CYDU1' or data[8:24] != v.s['nonce']:
        stop('this undo file belongs to another HD2DATA.BIN')
    if struct.unpack_from('<Q', data, 24)[0] != v.s['generation']:
        stop('the phone has been used since; remove the packages in Cydia instead')
    old = zlib.decompress(data[32:])
    for i in range(0, len(old), 4100):
        v.seek(struct.unpack_from('<I', old, i)[0] * 4096)
        v.write(old[i + 4:i + 4100])
    v.flush()
    v.close()
    print('UNDONE')


if __name__ == '__main__':
    main()
