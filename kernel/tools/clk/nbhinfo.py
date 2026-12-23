#!/usr/bin/env python3
"""List the sections of an HTC NBH (read-only) and flag what flashing it would
replace. Use it on any NBH before it goes near the phone, e.g. a Windows
Mobile ROM kept for recovery.

Usage: nbhinfo.py <file.nbh>

Section types (HTC NBH convention): 0x100-0x1FF IPL, 0x200-0x2FF SPL
(bootloader: would replace HSPL), 0x300-0x3FF radio, 0x400 OS (where cLK or
Windows Mobile lives), 0x600/0x601 splash screens. Exit status: 0 = only OS
and/or splash sections; 1 = contains IPL/SPL/radio or unknown sections;
2 = not parseable.
"""
import struct
import sys

KINDS = [(0x100, 0x1FF, "IPL  - replaces the first-stage loader. DO NOT FLASH"),
         (0x200, 0x2FF, "SPL  - replaces HSPL. DO NOT FLASH"),
         (0x300, 0x3FF, "RADIO - replaces the radio firmware. Needs separate approval"),
         (0x400, 0x400, "OS   - replaces Windows Mobile / cLK (expected)"),
         (0x600, 0x601, "SPLASH - boot splash image (harmless)")]


def kind(t):
    for lo, hi, text in KINDS:
        if lo <= t <= hi:
            return text
    return "UNKNOWN - do not flash before review"


def main(path):
    d = open(path, "rb").read()
    if not d.startswith(b"R000FF\n"):
        print("not an NBH (no R000FF prefix)")
        return 2
    pos, dbh = 7 + 16, bytearray()
    while pos + 9 <= len(d):
        n, sl, flag = struct.unpack_from("<IIB", d, pos)
        pos += 9
        if flag == 1:
            dbh += d[pos:pos + n]
            pos += n + sl
        elif flag == 2:
            break
        else:
            print("unexpected block flag %d at %#x" % (flag, pos - 9))
            return 2
    # DBH magic: 'HTCIMAGE' as 8 bytes (HTC tools) or as 8 x u32 (yang).
    if dbh[:8] == b"HTCIMAGE":
        h = 8
    elif dbh[:32] == struct.pack("<8I", *map(ord, "HTCIMAGE")):
        h = 32
    else:
        print("unknown DBH header")
        return 2
    device = dbh[h:h + 32].split(b"\0")[0].decode("latin-1")
    types = struct.unpack_from("<32I", dbh, h + 32)
    lens = struct.unpack_from("<32I", dbh, h + 288)
    cid = dbh[h + 416:h + 448].split(b"\0")[0].decode("latin-1")
    ver = dbh[h + 448:h + 464].split(b"\0")[0].decode("latin-1")
    print("device=%s cid=%s version=%s" % (device, cid, ver))
    bad = False
    for i in range(32):
        if types[i] or lens[i]:
            k = kind(types[i])
            bad |= not (k.startswith("OS") or k.startswith("SPLASH"))
            print("  section %2d type 0x%03x %10d bytes  %s" % (i, types[i], lens[i], k))
    print("VERDICT:", "contains sections that are NOT OS/splash" if bad else "OS/splash only")
    return 1 if bad else 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        print(__doc__)
        sys.exit(2)
    sys.exit(main(sys.argv[1]))
