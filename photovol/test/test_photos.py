"""test_photos.py SCRATCH-DIR   photos.py on a copy of release-test's ROOTFS.HFS (1.8 GB, removed at the end) and a 400 MB HD2DATA.BIN. Pictures are random bytes."""
import contextlib
import ctypes
import gc
import hashlib
import io
import os
import random
import shutil
import struct
import subprocess
import sys
import traceback

sys.dont_write_bytecode = True
V = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, V)
import photos as P  # noqa: E402
hfs, hfsedit, persist = P.hfs, P.hfsedit, P.persist

T = os.path.abspath(sys.argv[1])
os.makedirs(T)
BASE, DATA, R = T + r'\ROOTFS.HFS', T + r'\HD2DATA.BIN', random.Random(5)
Z = [T + r'\p%d.zip' % i for i in range(7)]
ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)     # Idle, also for the programs it starts
sys.stdout.reconfigure(errors='replace')


def run(f, *a):
    """(exit text or '', printed text)"""
    out = io.StringIO()
    with contextlib.redirect_stdout(out):
        try:
            f(*a)
            end = ''
        except SystemExit as x:
            end = str(x)
    gc.collect()
    return end, out.getvalue()


def ok(f, *a):
    end, out = run(f, *a)
    assert not end, (end, out)
    return out


def no(word, f, *a):
    """refused, with this word in the message, and HD2DATA.BIN not changed"""
    before = digest(DATA)
    end, out = run(f, *a)
    assert word in end, (word, end, out)
    assert digest(DATA) == before
    print('  refused as it should be: ' + end[:150])


def digest(name):
    with open(name, 'rb') as f:
        return hashlib.file_digest(f, 'sha1').hexdigest() if os.path.exists(name) else ''


def everything():
    """the volume as the phone would see it, one checksum; and all records outside the media folders"""
    v, h = persist.open_view(T), hashlib.sha1()
    v.seek(0)
    for _ in range(0, v.size, 1 << 20):
        h.update(v.read(1 << 20))
    vol = hfs.Volume(v)
    media = {vol.lookup(P.MEDIA)['cnid']}
    recs = vol.records()
    while True:
        more = {r['cnid'] for r in recs.values() if r['parent'] in media and r['type'] == 1} - media
        if not more:
            break
        media |= more
    system = {k: r['raw'] for k, r in recs.items() if k[0] not in media and r['cnid'] not in media}
    v.close()
    return h.hexdigest(), system


def life(changes):
    """what the phone would have written: Edit on the storage"""
    v = persist.open_view(T, True)
    vol = hfs.Volume(v)
    e = P.Edit(vol)
    changes(e)
    for o, d in e.data + e.tables():
        v.seek(o)
        v.write(d)
    hfsedit.check(hfs.Volume(v))
    v.flush()
    v.close()


DATES = [3440000000, 3440000100, 3440000100, 3440000200, 0]
NOTES = [['com.apple.assetsd.UUID', P.base64.b64encode(bytes(range(16))).decode()], ['com.apple.assetsd.creatorBundleID', P.base64.b64encode(b'com.example.x').decode()]]
truth = {}


def entry(path, folder=False, notes=()):
    return dict(path=path, dir=folder, uid=501, gid=501, mode=0o040755 if folder else 0o100644, dates=DATES, finder='' if folder else bytes(16).hex(), notes=list(notes))


def picture(e, parent, path, size, notes=NOTES):
    truth[path] = R.randbytes(size)
    e.add_file(parent, entry(path, notes=notes), path.rpartition('/')[2], truth[path])


def folder(e, parent, path):
    e.add_folder(parent, entry(path, True), path.rpartition('/')[2])
    return e.recs[(parent, path.rpartition('/')[2])]['cnid']


def first_days(e):
    f = {n: e.find(P.MEDIA + '/' + n)[0]['cnid'] for n in P.FOLDERS}
    a = folder(e, f['DCIM'], 'DCIM/100APPLE')
    for i in range(1, 41):
        picture(e, a, 'DCIM/100APPLE/IMG_%04d.JPG' % i, R.randrange(1, 3 << 20))
    whole, e.runs = e.runs, [[r[0] + 40 * k, 30] for r in e.runs if r[1] > 4000 for k in range(5)][:5]
    picture(e, a, 'DCIM/100APPLE/IMG_0041.PNG', 130 * 8192 + 17)                     # in five pieces
    e.runs = whole
    e.runs = [r for r in e.runs if r[1] > 4000]
    for r in e.runs:
        r[0], r[1] = r[0] + 250, r[1] - 250
    truth['DCIM/100APPLE/EMPTY.JPG'] = b''
    e.add_file(a, entry('DCIM/100APPLE/EMPTY.JPG'), 'EMPTY.JPG', b'')
    b = folder(e, f['PhotoData'], 'PhotoData/Thumbnails')
    picture(e, b, 'PhotoData/Thumbnails/3303.ithmb', 5 << 20, [])
    picture(e, f['PhotoData'], 'PhotoData/Photos.sqlite', 700000, [])
    picture(e, f['PhotoData'], 'PhotoData/\u76f8\u518c \u00e9.plist', 300, [])
    # a picture put in place with a second name, as the picture writer does
    private = e.recs[(2, '\0\0\0\0HFS+ Private Data')]['cnid']
    picture(e, private, 'iNode777', 900000)
    truth['DCIM/100APPLE/IMG_0042.JPG'] = truth.pop('iNode777')
    link = dict(entry('x'), finder=(P.HARD_LINK + bytes(8)).hex(), mode=0o100444, uid=0, gid=0)
    e.add_file(a, link, 'IMG_0042.JPG', b'')
    k = (a, 'IMG_0042.JPG')
    raw = bytearray(e.recs[k]['raw'])
    struct.pack_into('>I', raw, 44, 777)
    e.recs[k] = dict(e.recs[k], raw=bytes(raw))
    e.tree.change((a, hfsedit.units(k[1])), bytes(raw))
    # the system changes too, as with packages
    lib = e.find('/private/var/mobile/Library')[0]['cnid']
    d = folder(e, lib, 'photos-test-package')
    truth.pop('s', 0)
    e.add_file(d, entry('status'), 'status', b'Package: test\n' * 3000)


def compare_zip(name, only=None):
    with P.zipfile.ZipFile(name) as z:
        names = {n[6:] for n in z.namelist() if n.startswith('Media/')}
        assert names == set(only if only is not None else truth), names ^ set(truth)
        for n in names:
            assert z.read('Media/' + n) == truth[n], n


def tool(*a):
    """persist.py as the owner runs it"""
    r = subprocess.run([sys.executable, '-B', persist.__file__] + list(a), capture_output=True, text=True, errors='replace', creationflags=0x08000000)
    print(r.stdout)
    if r.returncode:
        sys.exit(r.stderr.strip() or 'exit code %d' % r.returncode)


def other_card(name, out):
    """a good zip with the same names and other pictures"""
    with P.zipfile.ZipFile(name) as z, P.zipfile.ZipFile(out, 'w') as o:
        listed = P.json.loads(z.read(P.LIST))
        for e in listed['items']:
            if not e['dir']:
                d = R.randbytes(e['size'])
                e['sha256'] = hashlib.sha256(d).hexdigest()
                o.writestr('Media/' + e['path'], d)
        o.writestr(P.LIST, P.json.dumps(listed))
    P.read_list(out)


def write_all(writes):
    with open(BASE, 'r+b') as f:
        for o, d in writes:
            f.seek(o)
            f.write(d)


def main():
    print('copy of ROOTFS.HFS')
    shutil.copyfile(os.path.dirname(V) + r'\release-test\ios6\ROOTFS.HFS', BASE)
    place = persist.Place(T)
    ok(persist.create, place, 400, True)
    os.rename(DATA, DATA + 'x')
    assert 'no HD2DATA.BIN' in run(P.save, T, Z[0], True)[0]
    os.rename(DATA + 'x', DATA)
    ok(P.save, T, Z[0], True)
    compare_zip(Z[0], [])
    print('empty phone: saved')
    life(first_days)
    before = digest(DATA)
    ok(P.save, T, Z[1], False)
    assert not os.path.exists(Z[1])
    print(ok(P.save, T, Z[1], True).strip())
    compare_zip(Z[1])
    print(ok(P.check, T, Z[1]).strip())
    assert digest(DATA) == before
    no('NOT OK', P.check, T, Z[0])
    no('exists already', P.save, T, Z[1], True)
    print('--- one more picture, and one that was changed, after the save')

    def later(e):
        picture(e, e.find(P.MEDIA + '/DCIM/100APPLE')[0]['cnid'], 'DCIM/100APPLE/\u7167\u7247 0043.JPG', 12345)
    life(later)
    no('NOT OK: 1 of', P.check, T, Z[1])
    ok(P.save, T, Z[2], True)
    compare_zip(Z[2])
    ok(P.check, T, Z[2])
    with open(Z[2], 'rb') as f:
        z = bytearray(f.read())
    z[len(z) // 3] ^= 1
    with open(Z[5], 'wb') as f:
        f.write(z)

    print('--- persist.py remove and empty (the real program)')
    other_card(Z[2], Z[6])
    for cmd in ('remove', 'empty'):
        no('photos or videos are in it', tool, cmd, T, '--write')
        no('the zip does not hold everything', tool, cmd, T, '--saved', Z[6], '--write')
        no('NOT OK: 1 of', tool, cmd, T, '--saved', Z[1], '--write')
        no('damaged', tool, cmd, T, '--saved', Z[5], '--write')
        no('--saved needs the zip', tool, cmd, T, '--saved', T + r'\none.zip', '--write')
    before = digest(DATA)
    ok(tool, 'remove', T, '--saved', Z[2])
    assert digest(DATA) == before
    print('  with the right zip, without --write: plan only')

    print('--- ROOTFS.HFS is changed before the save')
    vol = hfs.Volume(open(BASE, 'rb'))
    e = hfsedit.Edit(vol)
    e.add(e.find('/private/var/mobile/Library')[0]['cnid'], 'new-in-the-system', b'new' * 9000, 0, 0, 0o100644)
    change, old, base_before = e.writes(), [], digest(BASE)
    with open(BASE, 'rb') as f:
        for o, d in change:
            f.seek(o)
            old.append((o, f.read(len(d))))
    vol.f.close()
    write_all(change)
    before = digest(DATA)
    end, out = run(tool, 'remove', T, '--write')            # HD2DATA.BIN must stay: it still has the pictures
    assert end and os.path.exists(DATA) and digest(DATA) == before, (end, out)
    print('  remove without a zip: refused: ' + end[-150:])
    end, out = run(P.save, T, Z[3], True)
    print('  ' + out.strip().replace('\n', '\n  '), '\n ', end)
    compare_zip(Z[3])
    assert digest(DATA) == before
    assert bool(end) == ('NOT COMPLETE' in out)
    no('another ROOTFS.HFS', P.put, T, Z[2], True)
    # a picture whose page is not in the storage must be named, not guessed
    v = persist.View(place.base(), place.open(), journal=False)
    real = P.Alone.lost
    victim = next(n for n, r in P.Phone(T).items if n.endswith('IMG_0007.JPG'))
    a = next(r for n, r in P.Phone(T).items if n == victim)
    page = struct.unpack_from('>I', a['raw'], 104)[0] * 2
    P.Alone.lost = lambda self, p: p == page or real(self, p)
    end, out = run(P.save, T, Z[4], True)
    P.Alone.lost = real
    v.close()
    assert 'NOT EVERYTHING' in end and victim in out, (end, out)
    compare_zip(Z[4], set(truth) - {victim})
    print('  a picture with a lost page: named, all others saved')

    print('--- the whole order with the real programs: old ROOTFS.HFS back, remove --saved, change, create, put, check')
    write_all(old)
    assert digest(BASE) == base_before
    assert 'OK: all ' in ok(tool, 'remove', T, '--saved', Z[2], '--write') and not os.path.exists(DATA)
    write_all(change)
    ok(tool, 'create', T, '--mb', '400', '--write')
    fresh, base_sum = everything(), digest(BASE)
    new_file = digest(DATA)
    ok(P.put, T, Z[2], False)
    assert digest(DATA) == new_file
    no('damaged', P.put, T, Z[5], True)
    keep = P.KEEP_BLOCKS, P.KEEP_SLOTS, P.BATCH
    P.KEEP_BLOCKS = 1 << 20
    no('too little free space', P.put, T, Z[2], True)
    P.KEEP_BLOCKS, P.KEEP_SLOTS = keep[0], 1 << 20
    no('too small', P.put, T, Z[2], True)
    P.KEEP_SLOTS, P.BATCH = keep[1], 9 << 20
    flush, sup = persist.View.flush, persist.super_page
    for name, stop_at in (('before a portion', 2), ('inside a portion', 1), ('inside the next', 3)):
        count = [0]

        def cut(view):
            count[0] += 1
            if count[0] == stop_at:
                if name.startswith('before'):
                    raise SystemExit('cut')

                def none(*_a):
                    raise SystemExit('cut')
                persist.super_page = none
            flush(view)
        persist.View.flush = cut
        end, out = run(P.put, T, Z[2], True)
        persist.View.flush, persist.super_page = flush, sup
        assert end == 'cut', (end, out)
        v = persist.open_view(T)
        hfsedit.check(hfs.Volume(v))
        have = P.Phone(T)
        got = {e['path']: d for e, d in have.files() if d is not None}
        assert not have.bad and all(truth[n] == d for n, d in got.items())
        v.close()
        print('  interrupted %s: healthy, %d of %d files there' % (name, len(got), len(truth)))
    print(ok(P.put, T, Z[2], True).strip())
    print(ok(P.check, T, Z[2]).strip())
    now = everything()
    assert now[0] != fresh[0]
    a, b = fresh[1], now[1]
    assert a.keys() == b.keys() and all(a[k] == b[k] for k in a), 'something outside the media folders changed'
    v = hfs.Volume(persist.open_view(T))
    assert v.read_file('/private/var/mobile/Library/new-in-the-system') == b'new' * 9000 and (v.lookup('/private/var/mobile/Library')['cnid'], 'photos-test-package') not in v.records()
    r = v.lookup(P.MEDIA + '/DCIM/100APPLE/IMG_0042.JPG')
    assert v.data_fork(r).read() == truth['DCIM/100APPLE/IMG_0042.JPG'] and list(struct.unpack_from('>5I', r['raw'], 12)) == DATES
    print('  system files: those of the new ROOTFS.HFS, none of the old storage; second names became plain files; dates kept')
    v.f.close()
    done = digest(DATA)
    assert '0 files and folders to put' in ok(P.put, T, Z[2], True) and digest(DATA) == done
    ok(P.undo, T, Z[2] + '.undo', False)
    assert digest(DATA) == done
    ok(P.undo, T, Z[2] + '.undo', True)
    assert everything()[0] != fresh[0]                      # contents lie in blocks that are free again
    v = hfs.Volume(persist.open_view(T))
    got = hfsedit.check(v)
    assert everything()[1] == fresh[1] and not P.Phone(T).children.get(v.lookup(P.MEDIA + '/DCIM')['cnid'])
    v.f.close()
    print('  undone: tables as before', got)
    no('does not fit', P.undo, T, Z[2] + '.undo', True)

    print('--- the phone was started before put and has its own library')

    def own(e):
        e.add_file(e.find(P.MEDIA + '/PhotoData')[0]['cnid'], entry('PhotoData/Photos.sqlite'), 'Photos.sqlite', b'another library')
    life(own)
    no('own files', P.put, T, Z[2], True)
    assert digest(BASE) == base_sum
    print('ROOTFS.HFS never changed by photos.py')
    print('ALL OK')


bad = 0
try:
    main()
except BaseException:                                       # shown here, so that no open file is left when the folder goes
    traceback.print_exc()
    bad = 1
finally:
    gc.collect()
    shutil.rmtree(T, ignore_errors=True)
sys.exit(bad)
