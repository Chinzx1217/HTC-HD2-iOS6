"""Apps: list, install from an .ipa file, remove.

An app gets a folder of its own like one from iTunes: /private/var/mobile/Applications/<number>/ with Documents, Library, tmp and NAME.app.
Then iOS takes it for a "user" app: it can be deleted on the phone (hold the icon, X), with everything it saved. PLACE = "system" is the old way,
/Applications, where Cydia of this port runs from; no X there. An app that went there is moved when it is installed again; what it saved
is in the common /private/var/mobile and is not taken along. Neither place has been tried on the phone.
iOS keeps a list of all apps; it is taken away, so iOS makes it again at the next start and the new icon is on the home screen.
Refused, with nothing written: apps from the App Store (encrypted), apps for newer iOS or other processors, files changed after signing."""
import io
import os
import plistlib
import re
import struct
import uuid
import zipfile

import hfs_edit
import macho
from card import Problem

MINE, SYSTEM = '/private/var/mobile/Applications', '/Applications'
CACHES = '/private/var/mobile/Library/Caches'
LISTS = (CACHES + '/com.apple.mobile.installation.plist', CACHES + '/com.apple.LaunchServices-045.csstore')
PLACE = 'user'                                  # or 'system', see above
MARK = 'HD2-Songs.plist'                        # in an app that went into /Applications (older version); only such ones can be removed there
NEWEST = (6, 1, 6)


def version(text):
    return tuple(int(x) for x in re.findall(r'\d+', str(text))[:3]) or (0,)


class Ipa:
    """an .ipa file, looked at completely before anything is written; raises Problem"""

    def __init__(self, path):
        try:
            with zipfile.ZipFile(path) as z:
                self._read(z)
        except macho.Refused as e:
            raise Problem(e.word, *e.more)
        except (zipfile.BadZipFile, OSError, EOFError, NotImplementedError, RuntimeError, ValueError, LookupError, struct.error, plistlib.InvalidFileException):
            raise Problem('app_broken')
        self.size = sum(len(d) for d, _m in self.files.values())

    def _read(self, z):
        names = [i for i in z.infolist() if re.match(r'Payload/[^/]+\.app/', i.filename)]
        tops = {i.filename.split('/')[1] for i in names}
        if len(tops) != 1:
            raise Problem('app_none')
        self.folder, self.files, self.links = tops.pop(), {}, {}
        head = 'Payload/%s/' % self.folder
        info = plistlib.loads(z.read(head + 'Info.plist'))
        self.ident, self.program = str(info['CFBundleIdentifier']), str(info['CFBundleExecutable'])
        self.name = str(info.get('CFBundleDisplayName') or info.get('CFBundleName') or self.folder[:-4])
        self.version = str(info.get('CFBundleShortVersionString') or info.get('CFBundleVersion') or '')
        if not re.fullmatch(r'[A-Za-z0-9.\-_]{3,150}', self.ident) or '/' in self.program:
            raise Problem('app_broken')
        if self.ident.lower().startswith('com.apple.'):
            raise Problem('app_apple')
        least = version(info.get('MinimumOSVersion', '2.0'))
        if least > NEWEST:
            raise Problem('app_ios', str(info['MinimumOSVersion']))
        family = info.get('UIDeviceFamily', [1])
        if '1' not in [str(x) for x in (family if isinstance(family, list) else [family])]:
            raise Problem('app_ipad')
        needs = info.get('UIRequiredDeviceCapabilities', [])
        needs = [k for k, on in needs.items() if on] if isinstance(needs, dict) else needs
        if {'arm64', 'metal'} & set(needs):
            raise Problem('app_arch', 'arm64')
        if sum(i.file_size for i in names) > 1500 << 20:
            raise Problem('full')
        store = 'iTunesMetadata.plist' in z.namelist() or any(i.filename.startswith(head + 'SC_Info/') for i in names)
        self.signed = 0
        for i in names:
            inner = i.filename[len(head):]
            parts = inner.rstrip('/').split('/')
            if not inner or i.is_dir():
                continue
            if any(p in ('', '.', '..') for p in parts) or '\0' in inner or len(parts) > 40:
                raise Problem('app_broken')
            inner = hfs_edit.decomposed(inner)
            data, mode = z.read(i), i.external_attr >> 16
            if mode & 0o170000 == 0o120000:
                to = data.decode('utf-8')
                if to.startswith('/') or os.path.normpath('/x/' + os.path.dirname(inner) + '/' + to).replace('\\', '/').split('/')[1:2] != ['x']:
                    raise Problem('app_broken')
                self.links[inner] = to
                continue
            run = bool(mode & 0o111)
            if macho.is_program(data):
                data, what = macho.ready(data, self.ident if inner == self.program else self.ident + '.' + re.sub(r'[^A-Za-z0-9]', '-', parts[-1]), NEWEST)
                self.signed += what == 'signed'
                run = True
            self.files[inner] = data, 0o755 if run else 0o644
        if self.program not in self.files or not macho.is_program(self.files[self.program][0]):
            raise Problem('app_broken')
        if store:                               # from the App Store, but no longer encrypted: its protection was taken off
            raise Problem('app_crypt')


def info_of(v, path):
    try:
        return plistlib.loads(v.read_file(path + '/Info.plist'))
    except (FileNotFoundError, NotADirectoryError, IsADirectoryError, plistlib.InvalidFileException, ValueError):
        return None


def found(v):
    """[(identifier, name, version, folder of the app, folder to delete)] of the apps that can be removed here"""
    out = []

    def one(path, whole):
        i = info_of(v, path)
        if i and i.get('CFBundleIdentifier'):
            name = i.get('CFBundleDisplayName') or i.get('CFBundleName') or path.rsplit('/', 1)[1][:-4]
            out.append((str(i['CFBundleIdentifier']), str(name), str(i.get('CFBundleShortVersionString') or i.get('CFBundleVersion') or ''), path, whole))
    try:
        homes = [r['name'] for r in v.listdir(MINE) if r['type'] == 1]
    except FileNotFoundError:
        homes = []
    for h in homes:
        for r in v.listdir(MINE + '/' + h):
            if r['type'] == 1 and r['name'].endswith('.app'):
                one(MINE + '/' + h + '/' + r['name'], MINE + '/' + h)
    for r in v.listdir(SYSTEM):
        if r['type'] == 1 and r['name'].endswith('.app') and any(x['name'] == MARK for x in v.listdir(SYSTEM + '/' + r['name'])):
            one(SYSTEM + '/' + r['name'], SYSTEM + '/' + r['name'])
    return sorted(out, key=lambda a: a[1].lower())


def size_of(v, path):
    todo, total, under = [v.lookup(path)['cnid']], 0, {}
    for (parent, _n), r in v.records().items():
        under.setdefault(parent, []).append(r)
    while todo:
        for r in under.get(todo.pop(), ()):
            if r['type'] == 1:
                todo.append(r['cnid'])
            else:
                total += struct.unpack_from('>Q', r['raw'], 88)[0]
    return total


def look(k):
    """([(identifier, name, version, bytes)], free bytes)"""
    with k.reading() as (f, v):
        return [(i, n, ver, size_of(v, whole)) for i, n, ver, _p, whole in found(v)], k.room(f, v)


def forget_lists(c):
    for path in LISTS:
        if c.look(path):
            c.delete(path)


def folders_for(c, path, uid, gid):
    parts = path.split('/')
    for n in range(2, len(parts) + 1):
        if not c.look('/'.join(parts[:n])):
            c.folder('/'.join(parts[:n]), uid, gid)


def install(k, path, step=lambda *_: None, place=None):
    """returns (name, version, True when an older one was replaced). An older one keeps its documents"""
    ipa, place, out = Ipa(path), place or PLACE, []

    def work(c):
        old = [a for a in found(c.v) if a[0] == ipa.ident]
        same = {str((info_of(c.v, SYSTEM + '/' + r['name']) or {}).get('CFBundleIdentifier')) for r in c.v.listdir(SYSTEM) if r['type'] == 1}
        if ipa.ident in same and not old or len(old) > 1:
            raise Problem('app_there')
        try:
            if old:
                c.delete_tree(old[0][3])
            if place == 'user':
                home = old[0][4] if old and old[0][4] != old[0][3] else MINE + '/' + str(uuid.uuid4()).upper()
                uid = gid = 501
                folders_for(c, MINE, 501, 501)
                for d in ('', '/Documents', '/Library', '/Library/Caches', '/Library/Preferences', '/tmp'):
                    c.folder(home + d, uid, gid)
                top = home + '/' + ipa.folder
            else:
                uid, gid, top = 0, 0, SYSTEM + '/' + ipa.folder
                if top.rsplit('/', 1)[1] in {r['name'] for r in c.v.listdir(SYSTEM)} - {a[3].rsplit('/', 1)[1] for a in old}:
                    raise Problem('app_there')
                c.folder('/private/var/mobile/Documents', 501, 501)
            c.folder(top, uid, gid)
            for name, (data, mode) in ipa.files.items():
                if place != 'user' and name == MARK:
                    continue
                folders_for(c, (top + '/' + name).rsplit('/', 1)[0], uid, gid)
                c.file(top + '/' + name, data, uid, gid, mode)
            for name, to in ipa.links.items():
                folders_for(c, (top + '/' + name).rsplit('/', 1)[0], uid, gid)
                c.link(top + '/' + name, to, uid, gid)
            if place != 'user':
                c.file(top + '/' + MARK, plistlib.dumps(dict(CFBundleIdentifier=ipa.ident)), uid, gid)
            forget_lists(c)
        except hfs_edit.Refused:
            raise Problem('full' if c.free * c.bs < ipa.size * 1.1 else 'special')
        if c.free < c.v.total_blocks // 20 + 64:
            raise Problem('full')
        out.append(bool(old))
    k.change([(ipa.size, work)], step)
    return ipa.name, ipa.version, out[0]


def remove(k, idents, step=lambda *_: None):
    """the apps with everything that they saved"""
    def work(c):
        have = {a[0]: a[4] for a in found(c.v)}
        if not set(idents) <= set(have):
            raise Problem('changed')
        try:
            for i in idents:
                c.delete_tree(have[i])
            forget_lists(c)
        except hfs_edit.Refused:
            raise Problem('special')
    k.change([(1, work)], step)


def pack(folder, name):
    """tests: an .ipa of a folder NAME.app"""
    out = io.BytesIO()
    with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as z:
        for top, _d, names in os.walk(folder):
            for n in names:
                p = os.path.join(top, n)
                z.write(p, 'Payload/%s/%s' % (name, os.path.relpath(p, folder).replace('\\', '/')))
    return out.getvalue()
