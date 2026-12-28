"""Pictures and videos of the phone: list, copy to the PC, add pictures.

Pictures go into Media/DCIM/nnnAPPLE as IMG_nnnn, as the camera does it, and into the library of iOS (Media/PhotoData/Photos.sqlite): the
rows of the picture, its place in the Camera Roll, its two small pictures in the thumbnail tables. The library is taken out, changed and
checked on the PC and goes back in the same change as the pictures. Without a library (Photos was never opened) iOS makes one itself.
"""
import contextlib
import datetime
import io
import os
import plistlib
import re
import sqlite3
import struct
import tempfile
import uuid

import card
import hfs_edit
import thumbs
from card import Problem

MEDIA = '/private/var/mobile/Media'
DCIM, DATA = MEDIA + '/DCIM', MEDIA + '/PhotoData'
BASE, COUNTER = DATA + '/Photos.sqlite', DATA + '/MISC/DCIM_APPLE.plist'
PICTURES, VIDEOS = ('.jpg', '.jpeg', '.png', '.tif', '.tiff', '.gif'), ('.mov', '.mp4', '.m4v', '.3gp')
KINDS = PICTURES + ('.bmp', '.webp')
TYPES = {'JPEG': ('.JPG', 'public.jpeg'), 'PNG': ('.PNG', 'public.png')}
APPLE_TIME = 978307200


def folders(v):
    try:
        return [r['name'] for r in v.listdir(DCIM) if r['type'] == 1 and re.fullmatch(r'\d{3}[A-Z0-9_]{5}', r['name'])]
    except FileNotFoundError:
        return []


def media(v):
    """[(folder/name, record with the contents)] oldest first"""
    out = []
    for d in folders(v):
        for r in v.listdir(DCIM + '/' + d):
            if r['type'] == 2 and r['name'].lower().endswith(PICTURES + VIDEOS):
                try:
                    out.append((d + '/' + r['name'], hfs_edit.real_file(v, r)))
                except FileNotFoundError:
                    pass
    return out


def look(k):
    """([(folder/name, bytes, date)], free bytes), newest first"""
    with k.reading() as (f, v):
        return [(n, v.data_fork(r).size, struct.unpack_from('>I', r['raw'], 12)[0] - 2082844800) for n, r in media(v)][::-1], k.room(f, v)


def copy_out(k, names, folder, step=lambda *_: None):
    """names None = all; returns the names of the new files"""
    out = []
    with k.reading() as (_f, v):
        have = dict(media(v))
        names = list(have) if names is None else names
        for i, n in enumerate(names):
            step(i, len(names))
            r = have.get(n)
            if not r:
                raise Problem('changed')
            out.append(card.save_new(folder, card.pc_name(n.split('/')[1], 'picture'), v.data_fork(r).read()))
            when = struct.unpack_from('>I', r['raw'], 12)[0] - 2082844800
            if when > 0:
                os.utime(os.path.join(folder, out[-1]), (when, when))
    return out


# ---- a picture from the PC ----

class Picture:
    """a file of the PC as it goes to the phone: JPEG and PNG as they are, everything else and what is too large for the phone as a new JPEG"""

    def __init__(self, path):
        from PIL import Image, ImageOps
        Image.MAX_IMAGE_PIXELS = 200_000_000
        with open(path, 'rb') as f:
            self.data = f.read()
        self.when = os.path.getmtime(path)
        with Image.open(io.BytesIO(self.data)) as im:
            self.turn = im.getexif().get(0x0112, 1)
            self.turn = self.turn if self.turn in range(1, 9) else 1
            taken = im.getexif().get_ifd(0x8769).get(0x9003) or im.getexif().get(0x0132)
            try:
                self.when = datetime.datetime.strptime(str(taken)[:19], '%Y:%m:%d %H:%M:%S').timestamp()
            except (ValueError, OverflowError, OSError):
                pass
            kind, size, exif = im.format, im.width * im.height, im.info.get('exif')
            slow = im.info.get('progressive') and size > 5_000_000
            self.new = kind not in TYPES or slow or size > (16_000_000 if kind == 'JPEG' else 5_000_000) or im.mode not in ('RGB', 'RGBA', 'L', 'LA', 'P')
            if self.new:
                most = 8_000_000
                whole = ImageOps.exif_transpose(im)
                if whole.mode in ('RGBA', 'LA', 'PA') or 'transparency' in whole.info:
                    ground = Image.new('RGBA', whole.size, 'white')
                    ground.alpha_composite(whole.convert('RGBA'))
                    whole = ground
                whole = whole.convert('RGB')
                if size > most:
                    whole.thumbnail([int(s * (most / size) ** 0.5) for s in whole.size], Image.LANCZOS)
                out, self.turn, kind = io.BytesIO(), 1, 'JPEG'
                more = {}
                if exif:
                    e = Image.Exif()
                    e.load(exif)
                    e.pop(0x0112, None)
                    more = dict(exif=e.tobytes())
                whole.save(out, 'JPEG', quality=93, **more)
                self.data = out.getvalue()
            else:
                whole = im
            self.width, self.height = whole.size
            small = whole if self.new else ImageOps.exif_transpose(whole)
            if small.mode not in ('RGB', 'L'):
                ground = Image.new('RGBA', small.size, 'white')
                ground.alpha_composite(small.convert('RGBA'))
                small = ground
            self.small = small.convert('RGB')
            if min(self.small.size) > 480:
                k = 480 / min(self.small.size)
                self.small = self.small.resize([round(s * k) for s in self.small.size], Image.LANCZOS)
        self.ext, self.uti = TYPES[kind]
        self.uid = uuid.uuid4().bytes


# ---- the library ----

@contextlib.contextmanager
def library(files):
    """files = {ending: bytes} of Photos.sqlite; gives an open sqlite3 connection, afterwards files[''] is the new library in one file"""
    with tempfile.TemporaryDirectory(prefix='hd2-') as d:
        name = os.path.join(d, 'Photos.sqlite')
        for end, data in files.items():
            if end != '-shm':                   # only an index of the -wal; SQLite makes it again
                with open(name + end, 'wb') as f:
                    f.write(data)
        db = sqlite3.connect(name, isolation_level=None)
        try:
            if db.execute('pragma integrity_check').fetchone()[0] != 'ok':
                raise Problem('library')
            db.execute('begin')
            yield db
            db.execute('commit')
            if db.execute('pragma integrity_check').fetchone()[0] != 'ok' or db.execute('pragma wal_checkpoint(truncate)').fetchone()[0]:
                raise Problem('library')
        except sqlite3.Error:
            raise Problem('library')
        finally:
            db.close()
        if os.path.exists(name + '-wal') and os.path.getsize(name + '-wal'):
            raise Problem('library')
        with open(name, 'rb') as f:
            files.clear()
            files[''] = f.read()


def new_row(db, entity, table, **values):
    """a row as Core Data writes it"""
    ent, top, most = db.execute('select Z_ENT, Z_SUPER, Z_MAX from Z_PRIMARYKEY where Z_NAME = ?', (entity,)).fetchone()
    if top:                                     # rows are counted at the entity above
        most = db.execute('select Z_MAX from Z_PRIMARYKEY where Z_ENT = ?', (top,)).fetchone()[0]
    pk = max(most, db.execute('select max(Z_PK) from ' + table).fetchone()[0] or 0) + 1
    db.execute('update Z_PRIMARYKEY set Z_MAX = ? where Z_ENT = ?', (pk, top or ent))
    values = dict(Z_PK=pk, Z_ENT=ent, Z_OPT=1, **values)
    db.execute('insert into %s (%s) values (%s)' % (table, ', '.join(values), ', '.join('?' * len(values))), list(values.values()))
    return pk


def into_library(db, folder, pictures):
    """pictures = [(name, Picture, place in the thumbnail tables)]"""
    try:
        roll = db.execute('select Z_PK from ZGENERICALBUM where ZKIND = 1000').fetchall()
        if len(roll) != 1:
            raise Problem('library')
        roll = roll[0][0]
        asset = db.execute("select Z_ENT from Z_PRIMARYKEY where Z_NAME = 'Asset'").fetchone()[0]
        order = db.execute('select max(Z_FOK_14ASSETS) from Z_8ASSETS where Z_8ALBUMS = ?', (roll,)).fetchone()[0] or 1024
        for name, p, index in pictures:
            when, order = p.when - APPLE_TIME, order + 1024
            a = new_row(db, 'Asset', 'ZGENERICASSET', ZCLOUDPLACEHOLDERKIND=0, ZCOMPLETE=1, ZFLAGGED=0, ZHEIGHT=p.height, ZWIDTH=p.width, ZKIND=0,
                        ZORIENTATION=p.turn, ZSAVEDASSETTYPE=3, ZTHUMBNAILINDEX=index, ZDATECREATED=when, ZMODIFICATIONDATE=when, ZSORTTOKEN=when,
                        ZDIRECTORY='DCIM/' + folder, ZFILENAME=name, ZTITLE=os.path.splitext(name)[0], ZUNIFORMTYPEIDENTIFIER=p.uti, ZUUID=p.uid)
            more = new_row(db, 'AdditionalAssetAttributes', 'ZADDITIONALASSETATTRIBUTES', ZHIGHDYNAMICRANGETYPE=1, ZORIGINALFILESIZE=len(p.data),
                           ZORIGINALHEIGHT=p.height, ZORIGINALWIDTH=p.width, ZORIGINALORIENTATION=p.turn, ZASSET=a, Z14_ASSET=asset, ZDURATION=0.0,
                           ZORIGINALFILENAME=name)
            db.execute('update ZGENERICASSET set ZADDITIONALATTRIBUTES = ? where Z_PK = ?', (more, a))
            db.execute('insert into Z_8ASSETS (Z_8ALBUMS, Z_14ASSETS, Z_FOK_14ASSETS) values (?, ?, ?)', (roll, a, order))
        n = len(pictures)
        db.execute('update ZGENERICALBUM set Z_OPT = Z_OPT + 1, ZCACHEDCOUNT = ifnull(ZCACHEDCOUNT, 0) + ?, ZCACHEDPHOTOSCOUNT = ifnull(ZCACHEDPHOTOSCOUNT, 0) + ?, '
                   'ZKEYASSET = ?, Z14_KEYASSET = ? where Z_PK = ?', (n, n, a, asset, roll))
    except (sqlite3.Error, TypeError):
        raise Problem('library')


def gather(paths):
    """(pictures, number of other files) from files and folders"""
    out, other = [], 0
    for p in paths:
        p = os.path.abspath(p)
        if os.path.isdir(p):
            out += [os.path.join(t, x) for t, _d, names in os.walk(p) for x in sorted(names) if x.lower().endswith(KINDS)]
        elif p.lower().endswith(KINDS):
            out.append(p)
        else:
            other += 1
    return out, other


def add(k, paths, step=lambda *_: None):
    """returns (names on the phone, [(name on the PC, why not)], number that were made smaller or changed into JPEG)"""
    new, left, changed = [], [], [0]
    with k.reading() as (f, v):
        room = k.room(f, v) - (8 << 20)
        todo = []
        for p in paths:
            try:
                size = os.path.getsize(p)
            except OSError:
                left.append((os.path.basename(p), 'read'))
                continue
            if size + 40000 > room:
                left.append((os.path.basename(p), 'room'))
            else:
                room -= size + 40000
                todo.append((p, size))

    def batch(part):
        def work(c):
            pictures = []
            for path, _size in part:
                try:
                    pictures.append(Picture(path))
                    changed[0] += bool(pictures[-1].new)
                except Exception:               # whatever the picture reader says: this is no picture for the phone
                    left.append((os.path.basename(path), 'read'))
            if pictures:
                new.extend(put_in(c, pictures))
        return sum(s for _p, s in part) + 4096, work
    if todo:
        k.change([batch(p) for p in card.packs(todo, lambda t: t[1])], step)
    return new, left, changed[0]


def put_in(c, pictures):
    v, out = c.v, []

    def old(path):
        r = c.look(path)
        return v.read_file(path) if r and r['type'] == 2 else None
    for path in (DCIM, DATA, DATA + '/MISC'):
        c.folder(path, 501, 501)
    counter = old(COUNTER)
    try:
        counter = plistlib.loads(counter) if counter else {}
    except (plistlib.InvalidFileException, ValueError):
        counter = {}
    used = {}
    for d in folders(v):
        for r in v.listdir(DCIM + '/' + d):
            m = re.match(r'IMG_(\d{4})\.', r['name'])
            if m:
                used[int(d[:3])] = max(used.get(int(d[:3]), 0), int(m[1]))
    folder = max([100, int(counter.get('DCIMLastDirectoryNumber', 100))] + list(used))
    last = max(int(counter.get('DCIMLastFileNumber', 0)) if folder == counter.get('DCIMLastDirectoryNumber') else 0, used.get(folder, 0))
    if last + len(pictures) > 9999:
        folder, last = folder + 1, 0
    name = '%dAPPLE' % folder
    c.folder(DCIM + '/' + name, 501, 501)
    for p in pictures:
        last += 1
        out.append(('IMG_%04d%s' % (last, p.ext), p))
        c.file(DCIM + '/' + name + '/' + out[-1][0], p.data, 501, 501, 0o644)
    c.put(COUNTER, plistlib.dumps({**counter, 'DCIMLastDirectoryNumber': folder, 'DCIMLastFileNumber': last}), 501, 501)
    files = {end: old(BASE + end) for end in ('', '-wal', '-shm')}
    files = {end: data for end, data in files.items() if data is not None}
    if files.get(''):
        with library(files) as db:
            first = db.execute('select max(ZTHUMBNAILINDEX) from ZGENERICASSET').fetchone()[0]
            first = 0 if first is None else max(first + 1, 0)
            thumbs.put(c, old, first, [(p, p.uid) for _n, p in out])
            into_library(db, name, [(n, p, first + i) for i, (n, p) in enumerate(out)])
        for end in ('-wal', '-shm'):
            if c.look(BASE + end):
                c.delete(BASE + end)
        c.put(BASE, files[''], 501, 501)
    return [name + '/' + n for n, _p in out]
