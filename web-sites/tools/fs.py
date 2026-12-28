"""fs.py find REGEX | grep REGEX PATHREGEX | get PATH OUTFILE | plist PATH     read-only look into release-pack\\ref\\ROOTFS.HFS"""
import plistlib
import pprint
import re
import sys
from pathlib import Path

W = Path(__file__).resolve().parents[2]
sys.dont_write_bytecode = True
sys.path[:0] = [str(W / 'wifi-panel' / 'tools')]
import hfs  # noqa: E402

IMAGE = W / 'release-pack' / 'ref' / 'ROOTFS.HFS'


def paths(v):
    rec = v.records()
    by = {r['cnid']: r for r in rec.values()}
    for r in rec.values():
        p, at = '', r
        while at and at['cnid'] != 2:
            p, at = '/' + at['name'] + p, by.get(at['parent'])
        yield p or '/', r


def main():
    a = sys.argv[1:]
    v = hfs.Volume(open(IMAGE, 'rb'))
    if a[0] == 'find':
        w = re.compile(a[1], re.I)
        for p, r in sorted(paths(v), key=lambda x: x[0]):
            if w.search(p):
                print('%s %9d %s' % ('d' if r['type'] == 1 else 'f', 0 if r['type'] == 1 else len(v.data_fork(r).read()) if len(a) > 2 else 0, p))
    elif a[0] == 'grep':
        w, q = re.compile(a[1].encode(), re.I), re.compile(a[2], re.I)
        for p, r in sorted(paths(v), key=lambda x: x[0]):
            if r['type'] == 2 and q.search(p):
                d = v.data_fork(r).read()
                hits = {m.group() for m in w.finditer(d)}
                if hits:
                    print(p, len(d), sorted(hits)[:12])
    elif a[0] == 'get':
        Path(a[2]).write_bytes(v.read_file(a[1]))
    elif a[0] == 'plist':
        pprint.pprint(plistlib.loads(v.read_file(a[1])), width=150)


sys.stdout.reconfigure(encoding='utf-8')
main()
