"""apply_home.py [write [my-lock] | undo [my-lock]]   the kernel then takes ONLY voice\\out2\\leo-search.dylib: Windows key, Home switch and the
Voice Control panel, which a short press of Home closes on the home screen too. One file changes: security\\leo_search_identity.h. Without a word: check only.
Goes together with tools\\card_home.py on the card. Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours.
Undo puts the header of voice\\out back. Made from apply_panel.py."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PLACE = W + r'\xnu-hd2\xnu\security\leo_search_identity.h'


def read(p):
    with open(p, 'rb') as f:
        return f.read()


def main():
    args = sys.argv[1:]
    if args[:1] not in ([], ['write'], ['undo']) or args[1:] not in ([], ['my-lock']):
        sys.exit(__doc__)
    old, new = (read(W + d + r'\leo_search_identity.h') for d in (r'\voice\out', r'\voice\out2'))
    if args[:1] == ['undo']:
        old, new = new, old
    if read(PLACE) != old:
        sys.exit('NOTHING WRITTEN: leo_search_identity.h in the tree is ' + ('already the wanted one' if read(PLACE) == new else 'not the expected one'))
    print('leo_search_identity.h is the expected one')
    if not args:
        return
    if os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
    with open(PLACE, 'wb') as f:
        f.write(new)
    assert read(PLACE) == new
    print('UNDONE: voice\\out' if args[0] == 'undo' else 'WRITTEN: this kernel takes only voice\\out2\\leo-search.dylib')


if __name__ == '__main__':
    main()