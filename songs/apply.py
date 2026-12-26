"""apply.py [check | write [my-lock] | undo [my-lock] | out DIR]     kernel: folder Music beside DCIM in "Photos on the PC" (leo_music=0 = as before)
apply.py panel [check | write | undo]                              Settings page: changes hd2-settings\\common2\\make.py, then make.py source, build
Two files in the kernel tree, changed at places found by their text (edits.py). undo runs the same changes backwards."""
import os
import sys

sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from edits import EDITS, PANEL  # noqa: E402

A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
MAKE, LOCK = W + r'\hd2-settings\common2\make.py', W + r'\out\BUILD.lock'


def build(edits, back=False):
    text, eol = {}, {}
    for name, a, b in (reversed(edits) if back else edits):
        if name not in text:
            with open(name, 'rb') as f:
                raw = f.read().decode('utf-8')
            eol[name] = '\r\n' if '\r\n' in raw else '\n'
            text[name] = raw.replace('\r\n', '\n')
        if back:
            a, b = b, a
        if text[name].count(a) != 1:
            sys.exit('STOP: %d places instead of 1 in %s for: %r; nothing written' % (text[name].count(a), os.path.basename(name), a[:70]))
        text[name] = text[name].replace(a, b)
    return {n: t.replace('\n', eol[n]).encode('utf-8') for n, t in text.items()}


def save(new):
    for name, data in new.items():
        with open(name, 'wb') as f:
            f.write(data)
        print('written', name)


def main():
    a = sys.argv[1:] or ['check']
    panel = a[0] == 'panel'
    if panel:
        a = a[1:] or ['check']
    edits = [(MAKE, x, y) for x, y in PANEL] if panel else [(A + n, x, y) for n, x, y in EDITS]
    if a[0] not in ('check', 'write', 'undo', 'out'):
        sys.exit(__doc__)
    new = build(edits, a[0] == 'undo')
    if a[0] == 'out':
        os.makedirs(a[1], exist_ok=True)
        return save({a[1] + '\\' + os.path.basename(n): d for n, d in new.items()})
    if a[0] == 'check':
        return print('OK: every place is there once, nothing written')
    if os.path.exists(LOCK) and 'my-lock' not in a and not panel:
        sys.exit('STOP: out\\BUILD.lock is there; my-lock = it is yours')
    save(new)


if __name__ == '__main__':
    main()
