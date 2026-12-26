"""apply.py [write [my-lock] | undo [my-lock]] [--tree DIR]
The kernel also takes a fourth exact leo-search.dylib: folderkeys\\made (the back key closes the keyboard of a folder name). The three it takes
now stay good, so kernel and card can change apart. Needs keyvib2\\apply.py search (the third) in the tree.
DIR = the folder with xnu-hd2 in it, default W; for the release tree W\\release-pack\\k. Files changed: security\\leo_search_identity.h and
security\\leo_photos_integrity.c. Without write/undo: check only. In W it refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours."""
import hashlib
import os
import re
import sys

ME = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(ME)


def read(p):
    with open(p, 'rb') as f:
        return f.read()


def fourth():
    lib, h = read(ME + r'\made\leo-search.dylib'), read(ME + r'\made\leo_search_identity.h').decode()
    size = re.search(r'LEO_SEARCH_BYTES (\d+)', h)[1]
    sha, cd = (re.search(n + r'\[\d+\]=\{([^}]*)\}', h)[1] for n in ('leo_search_sha256', 'leo_search_cdhash'))
    if bytes(int(x, 16) for x in sha.split(',')) != hashlib.sha256(lib).digest() or int(size) != len(lib):
        sys.exit('NOTHING WRITTEN: made\\ does not fit together')
    return ('/* or this one: folderkeys, the back key closes the keyboard of a folder name too */\n#define LEO_SEARCH4_BYTES %s\n'
            'static const unsigned char leo_search4_sha256[32]={%s};\nstatic const unsigned char leo_search4_cdhash[20]={%s};\n' % (size, sha, cd))


def edits(tree):
    x = tree + r'\xnu-hd2\xnu\security'
    c = 'leo_equal(hash,leo_search3_cdhash,20)||'
    d = '   error=leo_hash_sealed(&leo_seals[i],context,buffer,leo_search3_sha256,LEO_SEARCH3_BYTES,i);\n'
    return [(x + r'\leo_search_identity.h', '#endif', fourth() + '#endif'),
            (x + r'\leo_photos_integrity.c', c, 'leo_equal(hash,leo_search4_cdhash,20)||' + c),
            (x + r'\leo_photos_integrity.c', d, d + '  if((error==EACCES||error==EINVAL)&&i==LEO_SEARCH&&!leo_revoked)\n'
             '   error=leo_hash_sealed(&leo_seals[i],context,buffer,leo_search4_sha256,LEO_SEARCH4_BYTES,i);\n')]


def changed(tree, undo=False, start=None):
    texts = dict(start or {})
    for path, old, new in edits(tree):
        t = texts.get(path) or read(path)
        eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        old, new = (x.encode().replace(b'\n', eol) for x in (old, new))
        if t.count(new) != undo or (not undo and t.count(old) != 1):
            sys.exit('NOTHING WRITTEN: place not found exactly once in %s: %r' % (path, old[:60]))
        texts[path] = t.replace(new, old) if undo else t.replace(old, new)
    return texts


def main():
    args, tree = sys.argv[1:], W
    if '--tree' in args:
        i = args.index('--tree')
        tree = os.path.abspath(args[i + 1]) if args[i + 1:] else sys.exit(__doc__)
        del args[i:i + 2]
    if args[:1] not in ([], ['write'], ['undo']) or args[1:] not in ([], ['my-lock']):
        sys.exit(__doc__)
    undo = args[:1] == ['undo']
    texts = changed(tree, undo)
    print('all places found once:', ', '.join(texts))
    if not undo:
        assert all(t == read(p) for p, t in changed(tree, True, texts).items())
        print('undo would give back exactly the present files')
    if not args:
        return
    if tree == W and os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
    for p, t in texts.items():
        with open(p, 'wb') as f:
            f.write(t)
        assert read(p) == t
    print('UNDONE' if undo else 'WRITTEN')


if __name__ == '__main__':
    main()
