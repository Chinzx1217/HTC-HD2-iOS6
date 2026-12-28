"""wayback.py   used by card_radio_update.py, card_maps_update.py and card_wifi.py (28 Dec 2026): the old files as an ordinary write, "--old".
into_storage.py undo is refused as soon as the phone has written to its storage; this way works at any time.
keep   at --write the files that are about to be changed are copied from the card to the PC: folder HD2_UNDO + ".old", names in list.json
back   puts them in again: from the folder HD2_OLD=... when it is given (exactly what this phone had), else from release-pack\\ref\\ROOTFS.HFS
       (Radio 015AA24E, Maps 1.0 265AA9FA, Wi-Fi page 271957C3, daemon EF442B3D, Settings.plist 11B4AE95), only read, checked by hash.
Files that were new stay on the card; the old programs do not look at them."""
import hashlib
import json
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
REF = W + r'\release-pack\ref\ROOTFS.HFS'


def sha(b):
    return hashlib.sha256(b).hexdigest()


def keep(c, args, paths):
    name = os.environ.get('HD2_UNDO')
    if '--write' not in args or not name or not paths:
        return
    folder = name + '.old'
    os.makedirs(folder)
    table = {}
    for p in paths:
        if c.look(p):
            b = c.v.read_file(p)
            table[p] = sha(b)
            with open(folder + '\\' + table[p], 'wb') as f:
                f.write(b)
        else:
            table[p] = None
    with open(folder + r'\list.json', 'w', encoding='utf-8') as f:
        json.dump(table, f, indent=1)
    print('old files kept in', folder)


def old_files(paths, known, stop):
    """path -> old bytes, or None = was not there. known: path -> first digits of the versions that are allowed"""
    folder, out = os.environ.get('HD2_OLD'), {}
    if folder:
        with open(folder + r'\list.json', encoding='utf-8') as f:
            table = json.load(f)
        for p, h in table.items():
            if p not in paths:
                stop('%s belongs to another step' % folder)
            if h:
                with open(folder + '\\' + h, 'rb') as f:
                    out[p] = f.read()
                if sha(out[p]) != h:
                    stop('%s in %s is damaged' % (p, folder))
    else:
        sys.path.insert(0, W + r'\wifi-panel\tools')
        import hfs
        v = hfs.Volume(REF)
        for p in paths:
            try:
                out[p] = v.read_file(p)
            except FileNotFoundError:
                pass
    for p, heads in known.items():
        if p in out and not any(sha(out[p]).startswith(h) for h in heads):
            stop('the old %s is not one of the versions of before (%s)' % (p, sha(out[p])[:8]))
    if not any(p in out for p in known):
        stop('no old program found')
    return out


def back(c, paths, known, stop):
    done = []
    for p, data in sorted(old_files(paths, known, stop).items()):
        if not c.look(p):
            stop(p + ' is not on this card')
        if c.v.read_file(p) != data:
            c.put(p, data)
            done.append('%s %s' % (p.rsplit('/', 1)[1], sha(data)[:8].upper()))
    return 'OLD version back: ' + ', '.join(done) if done else None
