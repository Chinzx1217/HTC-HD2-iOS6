"""apply.py [check | write [my-lock] | undo [my-lock]]   the wheel while the phone switches off (leo_wheel=1). For the build AFTER B25.
Three new files beside IOS7LeoDisplay.cpp, one line in it, three places in kern_shutdown.c."""
import os
import sys

sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(H)
X = W + r'\xnu-hd2\xnu' + '\\'
A = r'iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
NEW = ['IOS6LeoWheel.h', 'leo_wheel_draw.h', 'leo_wheel_table.h']
D, S = A + 'IOS7LeoDisplay.cpp', r'bsd\kern\kern_shutdown.c'
MARK = (D, b'IOS6LeoWheel.h')          # says that the patch is in the tree. The other patches of B25+1 use this script with their own H, NEW, MARK, EDITS
EDITS = [
    (D, 'void ios7leo_register_display(IOService *platform)\n{\n', '#include "IOS6LeoWheel.h"\nvoid ios7leo_register_display(IOService *platform)\n{\n'),
    (S, 'extern volatile unsigned int leo_card_writes;\n', 'extern volatile unsigned int leo_card_writes;\nextern void ios6leo_wheel_start(void);		/* IOS6LeoWheel.h: neither of them waits */\nextern void ios6leo_wheel_stop(void);\n'),
    (S, '	if (paniced != RB_PANIC)\n		leo_shut_start(howto);\n', '	if (paniced != RB_PANIC) {\n		leo_shut_start(howto);\n		if ((howto & RB_QUICK) != RB_QUICK)\n			ios6leo_wheel_start();\n	}\n'),
    (S, '	if (paniced != RB_PANIC)\n		leo_shut("network down, power goes");\n', '	if (paniced != RB_PANIC) {\n		ios6leo_wheel_stop();\n		leo_shut("network down, power goes");\n	}\n'),
]


def read(p):
    with open(p, 'rb') as f:
        return f.read()


def build(undo, start=None):
    text = dict(start or {})
    for f, a, b in (reversed(EDITS) if undo else EDITS):
        text.setdefault(f, None)
        if text[f] is None:
            text[f] = read(X + f)
        if undo:
            a, b = b, a
        for end in (b'\r\n', b'\n'):
            x, y = (t.encode().replace(b'\n', end) for t in (a, b))
            if x in text[f]:
                break
        if text[f].count(x) != 1:
            sys.exit('NOTHING WRITTEN: %d times in %s: %r' % (text[f].count(x), f, a[:80]))
        text[f] = text[f].replace(x, y)
    return text


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else 'check'
    if mode not in ('check', 'write', 'undo'):
        sys.exit(__doc__)
    inside = MARK[1] in read(X + MARK[0])
    if inside != (mode == 'undo'):
        sys.exit('NOTHING WRITTEN: it is %s the tree' % ('already in' if inside else 'not in'))
    for f in NEW:
        there = os.path.exists(X + A + f)
        if there and (not inside or read(X + A + f) != read(H + '\\' + f)):
            sys.exit('NOTHING WRITTEN: another %s is in the tree' % f)
    text = build(inside)
    if any(read(X + f) != t for f, t in build(not inside, text).items()):
        sys.exit('NOTHING WRITTEN: the way back does not give the same bytes')
    print('%d files, all places found, the way back gives the same bytes' % len(text))
    if mode == 'check':
        return
    if sys.argv[2:] != ['my-lock'] and any(os.path.exists(W + r'\out' + n) for n in (r'\BUILD.lock', r'\BUILD2.lock')):
        sys.exit('NOTHING WRITTEN: a build lock exists')
    if not inside:
        for f in NEW:
            with open(X + A + f, 'wb') as o:
                o.write(read(H + '\\' + f))
    for f, t in text.items():
        with open(X + f, 'wb') as o:
            o.write(t)
    if inside:
        for f in NEW:
            os.remove(X + A + f)
    print('UNDONE' if inside else 'WRITTEN')


if __name__ == '__main__':
    main()