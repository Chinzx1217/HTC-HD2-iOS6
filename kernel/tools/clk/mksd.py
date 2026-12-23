#!/usr/bin/env python3
"""Derive an SD-card candidate from the cLK RUU NBH, changing only what
differs from a genuine HTC Leo NBH in the OS image header.

Usage: mksd.py <ruu LEOIMG.nbh> <out LEOIMG-sd.nbh>

Evidence (official RUU_Leo_S_HTC_GER_3.14.407.2 RUU_signed.nbh, parsed
statically): same R000FF container, 64 KB blocks, 128-byte block signatures,
32-byte HTCIMAGE magic, device PB8110000. Two differences vs cedesmith's
nbgen output used by every cLK NBH:
  1. sector 1 of the OS image ("MSFLSH50", Windows CE FLASH_LAYOUT_SECTOR):
     HTC's carries a region table (cbRegionEntries=0x54, 3 x 28-byte
     FlashRegion: XIP / READONLY_FILESYS / FILESYS, 64 sectors per block,
     0x20000 bytes per block); nbgen writes cbRegionEntries=0 (no regions)
     and zero-fills 100 bytes.
  2. the 16-byte initial signature field after "R000FF\\n": zeros in HTC's,
     "XDA-Developers! " in yang's.
This script writes a canonical two-region layout (XIP covering exactly the
blocks of the cLK partition, FILESYS = rest) in HTC's record format and
zeroes the initial signature. Everything else is byte-identical: cLK code,
MBR, sector tags, NBH header fields, block structure. cLK itself never reads
sector 1 or the MBR (it boots via ROMHDR, crt0.S:40-53; partitions start at
HTCLEO_FLASH_OFFSET, target/htcleo/init.c).
"""
import struct
import sys

SECTOR, TAG = 0x800, 8
SPB, BPB = 64, 0x20000          # sectors per block, bytes per block (as HTC's)


def read_nbh(path):
    d = open(path, "rb").read()
    assert d.startswith(b"R000FF\n")
    pos, dbh, blocks = 23, bytearray(), []
    while True:
        n, sl, fl = struct.unpack_from("<IIB", d, pos)
        pos += 9
        if fl == 1:
            dbh += d[pos:pos + n]
            blocks.append(n)
            pos += n + sl
        else:
            pos += sl
            break
    assert pos == len(d)
    return d, bytes(dbh)


def write_nbh(init_sig, dbh, block_len=0x10000, sign_len=128):
    out = bytearray(b"R000FF\n" + init_sig)
    pos = 0
    while True:
        n = min(block_len, len(dbh) - pos)
        out += struct.pack("<IIB", n, sign_len, 1) + dbh[pos:pos + n] + bytes(sign_len)
        pos += n
        if pos >= len(dbh):
            break
    out += struct.pack("<IIB", 0, sign_len, 2) + bytes(sign_len)
    return bytes(out)


def region(rtype, nlogical, compact):
    # FlashRegion: regionType, dwStartPhysBlock, dwNumPhysBlocks,
    # dwNumLogicalBlocks, dwSectorsPerBlock, dwBytesPerBlock, dwCompactBlocks
    return struct.pack("<7I", rtype, 0, 0, nlogical & 0xFFFFFFFF, SPB, BPB, compact)


def main(src, dst):
    d, dbh = read_nbh(src)
    h = 32
    types = struct.unpack_from("<32I", dbh, h + 32)
    offs = struct.unpack_from("<32I", dbh, h + 160)
    lens = struct.unpack_from("<32I", dbh, h + 288)
    assert [i for i in range(32) if types[i] or lens[i]] == [0] and types[0] == 0x400
    nb = bytearray(dbh[offs[0]:offs[0] + lens[0]])
    s1 = nb[(SECTOR + TAG):(SECTOR + TAG) + SECTOR]
    assert s1[:8] == b"MSFLSH50" and struct.unpack_from("<II", s1, 8) == (0, 0), "unexpected layout sector"
    mbr = nb[:SECTOR]
    ptype, start, count = mbr[0x1BE + 4], *struct.unpack_from("<II", mbr, 0x1BE + 8)
    assert ptype == 0x23 and start == 2
    xip_blocks = (start + count + SPB - 1) // SPB          # blocks holding MBR+layout+cLK
    regions = region(0, xip_blocks, 0) + region(2, -1, 2)  # XIP, FILESYS(rest)
    new_s1 = bytearray(b"\xff" * SECTOR)
    new_s1[0:16] = b"MSFLSH50" + struct.pack("<II", 0, len(regions))
    new_s1[16:16 + len(regions)] = regions
    nb[(SECTOR + TAG):(SECTOR + TAG) + SECTOR] = new_s1
    new_dbh = dbh[:offs[0]] + bytes(nb) + dbh[offs[0] + lens[0]:]
    out = write_nbh(bytes(16), new_dbh)
    open(dst, "wb").write(out)
    print("%s: %d bytes; XIP region %d block(s) + FILESYS rest; initial signature zeroed" % (dst, len(out), xip_blocks))


if __name__ == "__main__":
    if len(sys.argv) != 3:
        print(__doc__)
        sys.exit(2)
    main(sys.argv[1], sys.argv[2])
