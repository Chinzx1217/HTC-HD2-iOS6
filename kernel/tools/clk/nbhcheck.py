#!/usr/bin/env python3
"""Independent static check of a cLK NBH before it is flashed.

Usage: nbhcheck.py <LEOIMG.nbh> <lk.bin>

Re-parses the NBH block stream and the DBH header, and FAILS unless:
  - the block chain is well formed (flag 1 blocks, one final flag 2 block,
    128-byte zero signatures, nothing after the end);
  - the header says device PB8110000 and lists exactly ONE section, of type
    0x400 (OS). Any SPL, radio or splash section is rejected, so flashing this
    image cannot replace HSPL or the radio;
  - the OS section is cedesmith's nbgen layout: MBR (E9 FD FF ... 55 AA,
    partition type 0x23 from sector 2), MSFLSH50 sector, 0x800-byte sectors
    each followed by an 8-byte tag;
  - the payload starting at sector 2 is byte-identical to lk.bin.
"""
import struct
import sys

SECTOR, TAG = 0x800, 8


def fail(msg):
    print("FAIL:", msg)
    sys.exit(1)


def main(nbh_path, lk_path):
    d = open(nbh_path, "rb").read()
    lk = open(lk_path, "rb").read()
    if not (d.startswith(b"R000FF\nXDA-Developers! ") or d.startswith(b"R000FF\n" + bytes(16))):
        fail("bad NBH prefix (expected yang's or HTC's zeroed initial signature)")
    pos, dbh, finals = 23, bytearray(), 0
    while pos < len(d):
        n, sl, flag = struct.unpack_from("<IIB", d, pos)
        pos += 9
        if sl != 128:
            fail("signature length %d" % sl)
        if flag == 1:
            dbh += d[pos:pos + n]
            pos += n
        elif flag == 2:
            if n != 0:
                fail("final block has data")
            finals += 1
        else:
            fail("unknown block flag %d" % flag)
        if d[pos:pos + sl] != bytes(sl):
            fail("non-zero signature bytes")
        pos += sl
        if flag == 2:
            break
    if finals != 1 or pos != len(d):
        fail("block chain does not end exactly once at EOF")
    if dbh[:32] != struct.pack("<8I", *map(ord, "HTCIMAGE")):
        fail("bad DBH magic")
    h = 32
    device = dbh[h:h + 32].split(b"\0")[0]
    types = struct.unpack_from("<32I", dbh, h + 32)
    offs = struct.unpack_from("<32I", dbh, h + 160)
    lens = struct.unpack_from("<32I", dbh, h + 288)
    cid = dbh[h + 416:h + 448].split(b"\0")[0]
    ver = dbh[h + 448:h + 464].split(b"\0")[0]
    lang = dbh[h + 464:h + 480].split(b"\0")[0]
    used = [i for i in range(32) if types[i] or lens[i]]
    print("device=%s cid=%s version=%s language=%s" % (device.decode(), cid.decode(), ver.decode(), lang.decode()))
    for i in used:
        print("section %d: type 0x%x offset 0x%x length %d" % (i, types[i], offs[i], lens[i]))
    if device != b"PB8110000":
        fail("device id is not PB8110000 (HTC Leo)")
    if used != [0] or types[0] != 0x400:
        fail("image must contain exactly one OS (0x400) section and nothing else")
    if offs[0] != 512 or offs[0] + lens[0] != len(dbh):
        fail("section offset/length do not cover the DBH payload exactly")
    nb = bytes(dbh[offs[0]:offs[0] + lens[0]])
    if len(nb) % (SECTOR + TAG):
        fail("OS section is not a whole number of tagged sectors")
    sectors = [nb[i:i + SECTOR] for i in range(0, len(nb), SECTOR + TAG)]
    mbr = sectors[0]
    if mbr[:3] != b"\xe9\xfd\xff" or mbr[510:512] != b"\x55\xaa":
        fail("bad nbgen MBR")
    ptype, start, count = mbr[0x1BE + 4], *struct.unpack_from("<II", mbr, 0x1BE + 8)
    if ptype != 0x23 or start != 2:
        fail("unexpected partition entry type 0x%x start %d" % (ptype, start))
    if not sectors[1].startswith(b"MSFLSH50"):
        fail("missing MSFLSH50 sector")
    payload = b"".join(sectors[2:2 + count])
    if payload[:len(lk)] != lk:
        fail("payload at sector 2 differs from lk.bin")
    if payload[len(lk):].strip(b"\xff"):
        fail("non-FF bytes after lk.bin in the partition")
    print("OK: single OS section, nbgen layout valid, payload == lk.bin (%d bytes, %d sectors)" % (len(lk), count))


if __name__ == "__main__":
    if len(sys.argv) != 3:
        print(__doc__)
        sys.exit(2)
    main(sys.argv[1], sys.argv[2])
