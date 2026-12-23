"""Set the built-in extra boot arguments of an HD2 zImage.

MAGLDR does not hand startup.txt's cmdline to the kernel on the phone, so the
kernel carries a text slot (pexpert/arm/common/pe_bootargs.c) that is appended
to whatever command line arrives. The kernel sits uncompressed in the zImage,
so the slot is edited in the finished file; no rebuild.

  kargs.py IN                     show the slot
  kargs.py IN OUT "leo_sd_wide=0" write a copy with these arguments
"""
import sys

MARK = b'LEOXARGS>'
SLOT = 119                      # text bytes after the marker, NUL included


def find(z):
    i = z.find(MARK)
    if i < 0 or z.find(MARK, i + 1) >= 0:
        raise SystemExit('slot marker not found exactly once: not a kernel '
                         'built with the argument slot')
    return i + len(MARK)


def main(a):
    z = bytearray(open(a[0], 'rb').read())
    at = find(z)
    if len(a) == 1:
        print('[%s]' % bytes(z[at:at + SLOT]).split(b'\0')[0].decode('ascii'))
        return
    text = a[2].encode('ascii')
    if len(text) > SLOT - 1:
        raise SystemExit('too long: %d of %d' % (len(text), SLOT - 1))
    z[at:at + SLOT] = text + bytes(SLOT - len(text))
    open(a[1], 'wb').write(z)
    print('%s: %d bytes, extra args [%s]' % (a[1], len(z), a[2]))


if __name__ == '__main__':
    if len(sys.argv) not in (2, 4):
        raise SystemExit(__doc__)
    main(sys.argv[1:])
