"""test_photos.py CARD.qcow2 PICTURES    pictures into a system whose Photos library was made by iOS itself (a copy of an emulator card, not a phone's):
library sound, rows and small pictures right, everything read back, undo gives the same state."""
import hashlib
import os
import sqlite3
import struct
import sys
import tempfile

import cards
import card  # noqa: E402  (cards.py sets the path)
import photos
import thumbs


def say(name, ok, more=''):
    print('OK   ' if ok else 'WRONG', name, more, flush=True)
    if not ok:
        sys.exit(1)


def state(k):
    with k.reading() as (_f, v):
        return {p: r['raw'] for p, r in v.records().items()}, v.free_blocks


def inside(k):
    """rows of the library, the two tables"""
    with k.reading() as (_f, v):
        def old(path):
            try:
                return v.read_file(path)
            except FileNotFoundError:
                return None
        files = {e: old(photos.BASE + e) for e in ('', '-wal')}
        tables = [old(p) for p, _m in thumbs.TABLES]
        config = old(thumbs.CONFIG)
    if not files['']:
        return None, tables, config
    with tempfile.TemporaryDirectory(prefix='hd2-') as d:
        for e, data in files.items():
            if data:
                with open(d + '\\p.sqlite' + e, 'wb') as f:
                    f.write(data)
        db = sqlite3.connect(d + '\\p.sqlite')
        db.row_factory = sqlite3.Row
        ok = db.execute('pragma integrity_check').fetchone()[0]
        rows = [dict(r) for r in db.execute('select * from ZGENERICASSET order by Z_PK')]
        roll = [dict(r) for r in db.execute('select * from ZGENERICALBUM where ZKIND = 1000')]
        links = [tuple(r) for r in db.execute('select * from Z_8ASSETS')]
        keys = {r[1]: r[3] for r in db.execute('select Z_ENT, Z_NAME, Z_SUPER, Z_MAX from Z_PRIMARYKEY')}
        db.close()
    return (ok, rows, roll, links, keys), tables, config


if __name__ == '__main__':
    k = cards.Emu(sys.argv[1])
    paths = [os.path.join(sys.argv[2], n) for n in sorted(os.listdir(sys.argv[2]))]
    before, first = state(k), photos.look(k)[0]
    base, tables, config = inside(k)
    print('library:', base and (base[0], len(base[1]), 'pictures', base[4]), 'tables:', [t and len(t) for t in tables], 'configuration:', bool(config))
    new, left, changed = photos.add(k, paths)
    say('added', len(new) == len(paths) - 1 and left == [('bad.jpg', 'read')], '%s, %d changed' % (new, changed))
    say('listed', len(photos.look(k)[0]) == len(first) + len(new))
    with tempfile.TemporaryDirectory(prefix='hd2-') as d:
        out = photos.copy_out(k, new, d)
        same = 0
        good = [p for p in paths if not p.endswith('bad.jpg')]
        for n, p in zip(out, good):
            with open(d + '\\' + n, 'rb') as f, open(p, 'rb') as g:
                same += f.read() == g.read()
    say('copied back, the same bytes where nothing had to be changed', same == len(new) - changed, '%d the same' % same)
    if base:
        (ok, rows, roll, links, keys), tables2, _c = inside(k)
        fresh = rows[len(base[1]):]
        say('library sound', ok == 'ok' and rows[:len(base[1])] == base[1] and len(fresh) == len(new))
        say('rows', [r['ZDIRECTORY'][5:] + '/' + r['ZFILENAME'] for r in fresh] == new and roll[0]['ZKEYASSET'] == fresh[-1]['Z_PK'])
        say('all in the Camera Roll, numbers counted on', len(links) == len(base[3]) + len(new) and keys['GenericAsset'] == max(r['Z_PK'] for r in rows))
        if all(t is not None for t in tables):
            for t, size in zip(tables2, (28828, 12668)):
                say('small pictures at their places', all(t[size * r['ZTHUMBNAILINDEX'] + size - 28:][:16] == r['ZUUID'] for r in fresh))
    k.undo(k.last())
    say('undo: every record as before', state(k) == before)
    say('nothing in it any more', photos.look(k)[0] == first)
    print('ALL OK')
