"""apply.py [write [my-lock] | undo [my-lock]]   pdp_ip0, the network interface of the mobile connection. No argument = only look.

FIRST W\\cell\\modem\\apply.py write, then this. Undo in the other order.
Adds IOS6LeoCellNet.cpp and leo_cell_rules.h, one line in files.arm (so the next kernel build is a long one) and one call in IOS6LeoAudio.cpp.
Without the boot argument leo_cell=2 the call returns at once: no interface, no memory.
Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours. Undo puts exactly the old text back. NOT TESTED ON THE PHONE."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
X = W + r'\xnu-hd2\xnu'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
AUD, FILES = A + 'IOS6LeoAudio.cpp', X + r'\iokit\conf\files.arm'
NEW = [(A + n, HERE + '\\' + n) for n in ('IOS6LeoCellNet.cpp', 'leo_cell_rules.h')]
P = 'iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform/%s.cpp optional iokitcpp\n'
EDITS = [
    (FILES, P % 'IOS6LeoAudio', P % 'IOS6LeoAudio' + P % 'IOS6LeoCellNet'),
    (AUD, 'static void cell_register(void); /* IOS6LeoCell.h */\n', 'static void cell_register(void); /* IOS6LeoCell.h */\nextern "C" void ios6leo_cell_net_start(void); /* IOS6LeoCellNet.cpp */\n'),
    (AUD, ' cell_register(); /* Only with leo_cell. */\n', ' cell_register(); /* Only with leo_cell. */\n ios6leo_cell_net_start(); /* Only with leo_cell=2. */\n'),
]


def change(texts, undo):
    bad = 0
    for path, old, new in reversed(EDITS) if undo else EDITS:
        if path not in texts:
            with open(path, 'rb') as f:
                texts[path] = f.read()
        t = texts[path]
        eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', eol) for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1 or (not undo and t.count(b)):
            print('NO SINGLE MATCH', os.path.basename(path), t.count(a), repr(old[:80]))
            bad = 1
            continue
        texts[path] = t.replace(a, b)
    if bad:
        sys.exit('NOTHING WRITTEN (is W\\cell\\modem\\apply.py written?)')
    return texts


def main():
    args = sys.argv[1:]
    if args[:1] not in ([], ['write'], ['undo']):
        sys.exit(__doc__)
    undo = args[:1] == ['undo']
    there = [os.path.basename(n) for n, _ in NEW if os.path.exists(n)]
    if undo and len(there) != len(NEW) or not undo and there:
        sys.exit('NOTHING WRITTEN: in the tree are ' + (', '.join(there) or 'none') + ' of the new files')
    texts = change({}, undo)
    print('all places found;', len(texts), 'files would change,', len(NEW), 'are new')
    if not args:
        return
    if os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
    for p, t in texts.items():
        with open(p, 'wb') as f:
            f.write(t)
    for n, s in NEW:
        if undo:
            os.remove(n)
        else:
            with open(s, 'rb') as f, open(n, 'wb') as g:
                g.write(f.read())
    print('UNDONE' if undo else 'WRITTEN')


if __name__ == '__main__':
    main()
