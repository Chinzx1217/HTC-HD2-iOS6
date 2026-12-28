"""pull.py CARD.qcow2 PATH FOLDER     copies a folder with everything in it out of an emulator card, and prints the notes (xattrs) at the files"""
import os
import sys

sys.dont_write_bytecode = True
import peek  # noqa: E402

f, v = peek.volume(sys.argv[1])
sys.path[:0] = [peek.W + r'\photovol']
import photos  # noqa: E402

ids = {}


def go(path, to):
    os.makedirs(to, exist_ok=True)
    for r in v.listdir(path):
        p = v.perms(r)
        ids[r['cnid']] = path + '/' + r['name']
        size = v.data_fork(r).size if r['type'] == 2 else 0
        print('%s %o %d:%d %d %s flags=%x finder=%s' % ('d' if r['type'] == 1 else '-', p['mode'], p['uid'], p['gid'], size, path + '/' + r['name'], r['raw'][3], r['raw'][48:64].hex()))
        if r['type'] == 1:
            go(path + '/' + r['name'], to + '\\' + r['name'])
        else:
            with open(to + '\\' + r['name'].replace(':', '_'), 'wb') as o:
                o.write(v.data_fork(r).read())


go(sys.argv[2], sys.argv[3])
for cnid, notes in photos.attributes(v, set(ids)).items():
    for n, d in notes:
        print('NOTE', ids[cnid], n, len(d), d[:80])
