"""card_radio.py TARGET [--write]   TARGET = the mounted card like G:, a card image, or a bare ROOTFS.HFS
Adds the FM radio app (fm\\out\\Radio.app, built by build_app.py) as /Applications/Radio.app to ios6\\ROOTFS.HFS. From youtube\\tools\\card_app.py.
An older one of ours that is already there gets the files that changed, in their own blocks, and the files it does not have yet; nothing else is replaced. Without --write everything is planned and checked through an overlay only.
Can be run again: says "already installed". HD2_UNDO=FILE keeps the old bytes, tools\\undo.py puts them back.
New catalog entries go in with music\\hfs_add.py: real B-tree inserts, a full node is split, new IDs from the volume's own counter.
Every write goes through the undo journal. Stops before the first write if a name is taken or the free blocks do not suffice."""
import hashlib
import os
import plistlib
import struct
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path[:0] = [W + r'\wifi-panel\tools', W + r'\music']
import hfs  # noqa: E402
import rootfs_patch as rp  # noqa: E402
from hfs_add import Changes, Refused, tree_check  # noqa: E402
from hfs_add import check as check_changes  # noqa: E402

APPS, NAME, MODEL, SRC = '/Applications', 'Radio.app', 'Preferences.app', W + r'\fm\out\Radio.app'
BESIDE = os.path.join(os.path.dirname(os.path.abspath(__file__)), NAME)
SRC = BESIDE if os.path.isdir(BESIDE) else SRC      # a release folder brings its own app
KEEP_FREE = 512                                    # blocks that stay free for the system
WANT = {'Radio', 'Info.plist', 'Default.png', 'Icon.png', 'Icon@2x.png', 'Icon-Small.png', 'Icon-Small@2x.png'} | {'%s.lproj/%s.strings' % (a, b) for a in ('en', 'ja', 'zh-Hans', 'zh-Hant') for b in ('InfoPlist', 'Localizable')}
LATER = {'Icon-Small.png', 'Icon-Small@2x.png'}     # not in the first version of the app


def stop(text):
    sys.exit('STOP: %s; nothing written' % text)


if len(sys.argv) < 2 or set(sys.argv[2:]) - {'--write'}:
    sys.exit(__doc__)
disk, write = sys.argv[1].rstrip('\\'), '--write' in sys.argv
if len(disk) == 2:
    if not os.path.isfile(disk + r'\XNUNEW\zImage'):
        stop('this is not the HD2 card')
    where = (disk + r'\ios6\ROOTFS.HFS', None)
elif disk.upper().endswith('.HFS'):
    where = (disk, None)
else:
    where = (disk, 'ios6/ROOTFS.HFS')
    if write and rp.qemu_running():
        stop('quit the emulator first')

files = {}
for top, _dirs, names in os.walk(SRC):
    for n in names:
        with open(os.path.join(top, n), 'rb') as src:
            files[os.path.relpath(os.path.join(top, n), SRC).replace('\\', '/')] = src.read()
if set(files) != WANT:
    stop('the built app has other files than expected: %s' % sorted(set(files) ^ WANT))
assert files['Radio'][:4] == b'\xce\xfa\xed\xfe' and plistlib.loads(files['Info.plist'])['CFBundleExecutable'] == 'Radio'
folders = sorted({p.rsplit('/', 1)[0] for p in files if '/' in p})

f, _total = rp.open_target(*where, False)
v = hfs.Volume(f)
if v.sig != b'HX' or v.journal() != (False, True):
    stop('not the expected kind of volume')
bs, apps, before = v.bs, v.lookup(APPS), dict(v.records())


def bitmap_free(m):
    return sum(bin(x ^ 255).count('1') for x in m[:v.total_blocks >> 3]) + \
        sum(1 for q in range(v.total_blocks & ~7, v.total_blocks) if not m[q >> 3] >> (7 - (q & 7)) & 1)


def attributes(vol, path):
    p = vol.perms(vol.lookup(path))
    return p['uid'], p['gid'], p['mode']


model = {'folder': attributes(v, '%s/%s' % (APPS, MODEL)), 'program': attributes(v, '%s/%s/Preferences' % (APPS, MODEL)),
         'file': attributes(v, '%s/%s/Info.plist' % (APPS, MODEL))}      # as Apple's own apps: root:admin, 775 / 775 / 664
assert model == {'folder': (0, 80, 0o40775), 'program': (0, 80, 0o100775), 'file': (0, 80, 0o100664)}, model


def check(vol):
    tree_check(vol)                                 # root to leaves: order, links, index keys, node map, counts
    base = '%s/%s' % (APPS, NAME)
    for p, data in files.items():
        assert vol.read_file(base + '/' + p) == data, p
        assert attributes(vol, base + '/' + p) == model['program' if p == 'Radio' else 'file'], p
    assert {r['name'] for r in vol.listdir(base)} == {p.split('/')[0] for p in files}
    for p in [''] + ['/' + d for d in folders]:
        assert attributes(vol, base + p) == model['folder']
    for p in [APPS, base] + [base + '/' + d for d in folders]:
        raw, inside = vol.lookup(p)['raw'], vol.listdir(p)
        assert struct.unpack_from('>I', raw, 4)[0] == len(inside), p
        assert not raw[3] & 0x10 or struct.unpack_from('>I', raw, 84)[0] == sum(r['type'] == 1 for r in inside), p
    last, n, threads = None, 0, {}                  # the whole catalog: in order, counted, every ID leads back to its name
    for _pos, leaf, o in vol._leaves(vol.catalog):
        kl, parent, ln = struct.unpack_from('>HIH', leaf, o)
        k = (parent, struct.unpack_from('>%dH' % ln, leaf, o + 8))
        assert last is None or last < k
        last, n = k, n + 1
        if struct.unpack_from('>H', leaf, o + 2 + kl)[0] in (3, 4):
            up, un = struct.unpack_from('>IH', leaf, o + 2 + kl + 4)
            threads[parent] = (up, leaf[o + 12 + kl:o + 12 + kl + 2 * un].decode('utf-16-be'))
    assert n == struct.unpack_from('>I', vol.catalog.read(0, 512), 20)[0]
    ours = [vol.lookup(base)] + [vol.lookup(base + '/' + p) for p in folders + sorted(files)]
    assert all(threads[r['cnid']] == (r['parent'], r['name']) for r in ours) and len({r['cnid'] for r in vol.records().values()}) == len(vol.records())
    m, owned = vol.alloc.read(), set()
    for r in ours:
        for a, cnt in vol.data_fork(r).extents if r['type'] == 2 else ():
            for b in range(a, a + cnt):
                assert m[b >> 3] >> (7 - (b & 7)) & 1 and b not in owned
                owned.add(b)
    print('catalog in order, %d records; free blocks: header %d, bitmap %d' % (n, vol.free_blocks, bitmap_free(m)))
    assert bitmap_free(m) - vol.free_blocks == gap
    return owned


def short(data):
    return hashlib.sha256(data).hexdigest()[:16].upper()


NEW = '3F249F8973AEA848'                            # the program that was checked; another build must not get onto the card by accident
if short(files['Radio']) != NEW:
    stop('Radio is %s, not the checked build %s' % (short(files['Radio']), NEW))
try:
    print('program on the card %s, new %s' % (short(v.read_file('%s/%s/Radio' % (APPS, NAME))), short(files['Radio'])))
except FileNotFoundError:
    print('no Radio on the card yet; new %s' % short(files['Radio']))


alloc_old = v.alloc.read()
gap = bitmap_free(alloc_old) - v.free_blocks
if (apps['cnid'], NAME) in before:
    base = '%s/%s' % (APPS, NAME)
    try:
        ours = plistlib.loads(v.read_file(base + '/Info.plist'))['CFBundleIdentifier'] == 'org.htcleo.radio'
        ours = ours and {p.split('/')[0] for p in files} - LATER <= {r['name'] for r in v.listdir(base)} <= {p.split('/')[0] for p in files}
    except (KeyError, FileNotFoundError):
        ours = False
    if not ours:
        stop('another %s is on the card' % NAME)
    there = {r['name'] for r in v.listdir(base)}
    add = sorted(p for p in LATER if p not in there)
    old = [p for p in sorted(files) if p not in add and v.read_file(base + '/' + p) != files[p]]
    if not old and not add:
        check(v)
        print('PLAN OK, already installed')
        sys.exit()
else:
    old, add = None, []

CACHE = '/private/var/mobile/Library/Caches/com.apple.mobile.installation.plist'
try:
    listed = b'org.htcleo.radio' in v.read_file(CACHE)
except FileNotFoundError:
    print('no stored list of apps on this volume: iOS makes it at the next start')
else:
    print('stored list of apps: %s' % ('knows the app' if listed else 'DOES NOT KNOW the app; its icon may stay away until iOS makes that list again'))

# ---- room, before anything is laid out ----
blocks = {p: -(-len(d) // bs) for p, d in files.items()}
need = sum(blocks.values()) if old is None else sum(blocks[p] for p in old + add)
if v.free_blocks < need + KEEP_FREE:
    stop('%d free blocks, %d needed and %d must stay free' % (v.free_blocks, need, KEEP_FREE))
c = Changes(f)
try:
    base = '%s/%s' % (APPS, NAME)
    for p in old or ():
        c.replace(base + '/' + p, files[p])
        print('new contents for %s, %d bytes' % (p, len(files[p])))
    for p in [base] + [base + '/' + d for d in folders] if old is None else ():
        c.folder(p, *model['folder'][:2], model['folder'][2] & 0o7777)
    for p in sorted(files) if old is None else add:
        uid, gid, mode = model['program' if p == 'Radio' else 'file']
        c.file(base + '/' + p, files[p], uid, gid, mode & 0o7777)
    c.finish()
except Refused as e:
    stop(e)
ids = sorted(r['cnid'] for r in c.made.values())
writes = c.fresh + c.writes                         # contents, bitmap, catalog, volume header, in this order
was, now = (struct.unpack_from('>I', x, 40)[0] for x in (v.catalog.read(0, 512), c.tree.header))
print('catalog IDs %s; %d catalog nodes changed, %d of them new by splitting (%d free nodes left)' % ('%d..%d' % (ids[0], ids[-1]) if ids else 'none new', len(c.tree.dirty), was - now, now))


mine = {(c.look(p)['parent'], c.look(p)['name']) for p in c.replaced}
home = before[(apps['cnid'], NAME)]['cnid'] if old is not None else 0       # our folder, if it was there, and the language folders in it
homes = {home} | {r['cnid'] for r in before.values() if r['type'] == 1 and r['parent'] == home} if home else set()


def others(vol, owned):
    """every other record byte for byte as before, and none of our blocks belongs to another file"""
    now = vol.records()
    for k, r in before.items():
        if k != (apps['parent'], apps['name']) and k not in mine and not (add and k == (apps['cnid'], NAME)):
            assert now[k]['raw'] == r['raw'], k
        if r['type'] == 2 and r['parent'] not in homes:
            for fork in (vol.data_fork(r), hfs.Fork(vol, r['raw'][168:248], r['cnid'], 0xFF)):
                assert not any(a <= b < a + n for a, n in fork.extents for b in owned), k
    assert len(now) == len(before) + len(ids)


plan = c.plan()
check_changes(c, plan)
others(plan, check(plan))
print('PLAN OK, %d new entries, %d files with new contents, %d new blocks, %d writes' % (len(ids), len(old or ()), c.added_blocks, len(writes)))
if write:
    f.close()
    f, _ = rp.open_target(*where, True)
    for at, new in writes:
        f.seek(at)
        f.write(new)
    f.flush()
    os.fsync(f.fileno())
    f.close()
    f, _ = rp.open_target(*where, False)
    for at, new in writes:
        f.seek(at)
        assert f.read(len(new)) == new, at
    done = hfs.Volume(f)
    others(done, check(done))
    print('WRITTEN AND READ BACK OK')
f.close()
