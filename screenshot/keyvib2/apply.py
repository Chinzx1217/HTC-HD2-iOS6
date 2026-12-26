"""apply.py back   [write [my-lock] | undo [my-lock]]   the back key gives the short vibration of the on-screen keys (same level, same rules:
                                                      nothing at level 0, with a dark screen or while anything else vibrates). One place in
                                                      IOS7LeoHIDTouch.cpp, after all other keys are delivered.
apply.py search [write [my-lock] | undo [my-lock]]   the kernel also takes a third exact leo-search.dylib: keyvib2\\out2 (the search page
                                                      vibrates). The two files it takes now stay good, so kernel and card can change apart.
Two separate patches. Without write/undo: check only. Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours."""
import hashlib
import os
import re
import sys

ME = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(ME))
X = W + r'\xnu-hd2\xnu'
HID = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform\IOS7LeoHIDTouch.cpp'
IDH, INT = X + r'\security\leo_search_identity.h', X + r'\security\leo_photos_integrity.c'
LIB = 'f3ccc140b466dcbb56121d05ba5ee0c57e624208141e3589cb1e61f3bd8a9156'


def read(p):
    with open(p, 'rb') as f:
        return f.read()


def third():
    if hashlib.sha256(read(ME + r'\out2\leo-search.dylib')).hexdigest() != LIB:
        sys.exit('NOTHING WRITTEN: out2\\leo-search.dylib is not the tested file')
    h = read(ME + r'\out2\leo_search_identity.h').decode()
    size = re.search(r'LEO_SEARCH_BYTES (\d+)', h)[1]
    sha, cd = (re.search(n + r'\[\d+\]=\{([^}]*)\}', h)[1] for n in ('leo_search_sha256', 'leo_search_cdhash'))
    assert bytes(int(x, 16) for x in sha.split(',')).hex() == LIB
    return ('/* or this one: screenshot/keyvib2, the same with the key vibration on the search page */\n#define LEO_SEARCH3_BYTES %s\n'
            'static const unsigned char leo_search3_sha256[32]={%s};\nstatic const unsigned char leo_search3_cdhash[20]={%s};\n' % (size, sha, cd))


def edits(name):
    if name == 'back':
        a = 'extern "C" void ios6leo_keylight_key(void); /* IOS6LeoKeyLight.h */\n'
        b = ' if(backPressed){++leo_back_told;messageClients(LEO_BACK_MESSAGE,0,0);}\n'
        return [(HID, a, a + 'extern "C" int ios6leo_keyvib_set(unsigned key,unsigned value); /* IOS6LeoKeyVib.h; never waits */\n'),
                (HID, b, ' if(backPressed)(void)ios6leo_keyvib_set(2U/*LEO_KEYVIB_TAP*/,0U);\n' + b)]
    c = 'leo_equal(hash,leo_search2_cdhash,20)||'
    d = '   error=leo_hash_sealed(&leo_seals[i],context,buffer,leo_search2_sha256,LEO_SEARCH2_BYTES,i);\n'
    return [(IDH, '#endif', third() + '#endif'), (INT, c, 'leo_equal(hash,leo_search3_cdhash,20)||' + c),
            (INT, d, d + '  if((error==EACCES||error==EINVAL)&&i==LEO_SEARCH&&!leo_revoked)\n'
             '   error=leo_hash_sealed(&leo_seals[i],context,buffer,leo_search3_sha256,LEO_SEARCH3_BYTES,i);\n')]


def changed(name, undo=False, start=None):
    texts = dict(start or {})
    for path, old, new in edits(name):
        t = texts.get(path) or read(path)
        eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        old, new = (x.encode().replace(b'\n', eol) for x in (old, new))
        if t.count(new) != undo or (not undo and t.count(old) != 1):
            sys.exit('NOTHING WRITTEN: place not found exactly once in %s: %r' % (os.path.basename(path), old[:60]))
        texts[path] = t.replace(new, old) if undo else t.replace(old, new)
    return texts


def main():
    args = sys.argv[1:]
    if args[:1] not in (['back'], ['search']) or args[1:2] not in ([], ['write'], ['undo']) or args[2:] not in ([], ['my-lock']):
        sys.exit(__doc__)
    undo = args[1:2] == ['undo']
    texts = changed(args[0], undo)
    print('all places found once:', ', '.join(os.path.basename(p) for p in texts))
    if not undo:
        assert all(t == read(p) for p, t in changed(args[0], True, texts).items())
        print('undo would give back exactly the present files')
    if len(args) == 1:
        return
    if os.path.exists(W + r'\out\BUILD.lock') and args[2:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
    for p, t in texts.items():
        with open(p, 'wb') as f:
            f.write(t)
        assert read(p) == t
    print('UNDONE' if undo else 'WRITTEN')


if __name__ == '__main__':
    main()
