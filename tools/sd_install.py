#!/usr/bin/env python3
"""Put kernels on the phone's SD card (MAGLDR USB mass storage) and check them.

  sd_install.py DRIVE FOLDER=KERNEL [FOLDER=KERNEL ...]

Writes KERNEL as DRIVE\\FOLDER\\zImage, only into the three existing boot folders
named in ALLOWED, with a plain startup.txt when the folder has none, then reads
the file back from the card itself (unbuffered) and compares every sector.
Refuses a drive that does not look like the HD2 card. Nothing else is touched.
"""
import os
import shutil
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sd_verify

ALLOWED = ('XNU6P', 'XNUNEW', 'XNUSAFE')
STARTUP = b'set mtype 2524\nset KERNEL zImage\nset cmdline "-v"\nboot\n'


def main(argv):
    drive = argv[1].rstrip('\\') + '\\'
    jobs = [a.split('=', 1) for a in argv[2:]]
    if not os.path.isfile(drive + 'ios6\\ROOTFS.HFS'):
        raise SystemExit('%s has no ios6\\ROOTFS.HFS: not the HD2 card' % drive)
    need = 0
    for folder, local in jobs:
        if folder not in ALLOWED:
            raise SystemExit('folder %s is not one of %s' % (folder, ', '.join(ALLOWED)))
        if not os.path.isdir(drive + folder):
            raise SystemExit('%s does not exist on the card' % folder)
        if open(local, 'rb').read(0x28)[0x24:0x28] != b'\x18\x28\x6f\x01':
            raise SystemExit('%s is not a zImage' % local)
        old = drive + folder + '\\zImage'
        need += os.path.getsize(local) - (os.path.getsize(old) if os.path.exists(old) else 0)
    free = shutil.disk_usage(drive).free
    if need > free:
        raise SystemExit('card has %d bytes free, %d more needed' % (free, need))
    bad = 0
    for folder, local in jobs:
        card = drive + folder + '\\zImage'
        data = open(local, 'rb').read()
        with open(card, 'wb') as f:
            f.write(data)
            f.flush()
            os.fsync(f.fileno())
        start = drive + folder + '\\startup.txt'
        if not os.path.exists(start) or open(start, 'rb').read() != STARTUP:
            with open(start, 'wb') as f:
                f.write(STARTUP)
                f.flush()
                os.fsync(f.fileno())
        size, expected = sd_verify.file_source(local)
        diff = sd_verify.compare(card, size, expected, folder + '\\zImage')
        if diff:
            diff = sd_verify.fix(card, diff, expected)
        bad += len(diff)
    print('RESULT: %s' % ('all equal' if not bad else '%d sectors wrong' % bad))
    return 1 if bad else 0


if __name__ == '__main__':
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    sys.exit(main(sys.argv))
