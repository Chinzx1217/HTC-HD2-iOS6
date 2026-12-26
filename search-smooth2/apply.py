"""apply.py [write [my-lock] | undo [my-lock]]   the vsync message carries the number of the picture in its first value, as Apple's driver does.

Until now it carried the clock in nanoseconds there. QuartzCore (CA::Display::IOMFBDisplayLink::callback) compares that value with the last one as
a signed 32-bit number and starts at 0, so a new display link got nothing while bit 31 of the clock was set (2.1 of every 4.3 s): a page
stopped where the finger left it and jumped later. The time (values 2, 3) and the interval (4, 5) stay as they are.
One place in IOS7LeoDisplay.cpp. Without write/undo: check only. Refuses while out\\BUILD.lock or BUILD2.lock exists; `my-lock` = the lock is yours."""
import os
import sys

ME = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(ME)
SRC = r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform\IOS7LeoDisplay.cpp'
X = os.environ.get('SS2_TREE') or W + r'\xnu-hd2\xnu'      # SS2_TREE: a copy, for the test
OLD = '''    IOLockLock(transactionLock);uint64_t emittedCount=++vsyncCount;
    IOLockUnlock(transactionLock);
'''
NEW = OLD + '''    /* The first value is the number of the picture, not a time: a display link
     * compares it with its last one as a signed 32-bit number (from 0) and
     * drops the tick when it did not grow by its frame interval. */
    values[0]=(uint32_t)emittedCount;values[1]=(uint32_t)(emittedCount>>32);
'''


def read(p):
    with open(p, 'rb') as f:
        return f.read()


def changed(t, undo=False):
    eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
    old, new = (x.encode().replace(b'\n', eol) for x in (OLD, NEW))
    if t.count(old) != 1 or t.count(new) != undo:
        sys.exit('NOTHING WRITTEN: ' + ('the change is not in the file' if undo else 'place not found exactly once, or already changed'))
    return t.replace(new, old) if undo else t.replace(old, new)


def main():
    a = sys.argv[1:]
    if a[:1] not in ([], ['write'], ['undo']) or a[1:] not in ([], ['my-lock']):
        sys.exit(__doc__)
    undo = a[:1] == ['undo']
    now = read(X + SRC)
    new = changed(now, undo)
    if changed(new, not undo) != now:
        sys.exit('NOTHING WRITTEN: the way back does not give the same bytes')
    print('place found once; the way back gives exactly the present file')
    if not a:
        return
    if a[1:] != ['my-lock'] and any(os.path.exists(W + r'\out' + n) for n in (r'\BUILD.lock', r'\BUILD2.lock')):
        sys.exit('NOTHING WRITTEN: a build lock exists')
    with open(X + SRC, 'wb') as f:
        f.write(new)
    if read(X + SRC) != new:
        sys.exit('READ BACK DIFFERS')
    print('UNDONE' if undo else 'WRITTEN')


if __name__ == '__main__':
    main()
