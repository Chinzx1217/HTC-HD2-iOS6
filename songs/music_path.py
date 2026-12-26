"""music_path.py IN OUT               a copy of a finished zImage whose folder "Music" on the PC is Media/Music, where the HD2's own Music app plays from
music_path.py tree [write | undo]  the same one line in the kernel source, for the next build; undo it before songs\\apply.py undo
The kernel sits uncompressed in the zImage (tools\\kargs.py). The shorter path is filled up with zeros; the size stays."""
import hashlib
import os
import sys

OLD, NEW = b'/private/var/mobile/Media/iTunes_Control/Music\0', b'/private/var/mobile/Media/Music\0'
W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
H = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform\IOS6LeoPtp.h'


def main(a):
    if a and a[0] == 'tree':
        x, y = b'#define PTP_MUSIC "' + OLD[:-1] + b'"', b'#define PTP_MUSIC "' + NEW[:-1] + b'"'
        if a[1:] == ['undo']:
            x, y = y, x
        with open(H, 'rb') as f:
            t = f.read()
        if t.count(x) != 1:
            sys.exit('STOP: the line is not there; nothing written')
        if not a[1:]:
            return print('OK, nothing written')
        with open(H, 'wb') as f:
            f.write(t.replace(x, y))
        return print('written')
    if len(a) != 2:
        sys.exit(__doc__)
    with open(a[0], 'rb') as f:
        z = f.read()
    if z.count(OLD) != 1 or z.count(NEW):
        sys.exit('STOP: not a kernel with songs\\apply.py, or already changed; nothing written')
    if os.path.exists(a[1]):
        sys.exit('STOP: %s is there already' % a[1])
    n = z.replace(OLD, NEW.ljust(len(OLD), b'\0'))
    assert len(n) == len(z)
    with open(a[1], 'wb') as f:
        f.write(n)
    print('written %s, %d bytes, SHA-256 %s; bytes changed: %d' % (a[1], len(n), hashlib.sha256(n).hexdigest().upper(), sum(p != q for p, q in zip(z, n))))


main(sys.argv[1:])
