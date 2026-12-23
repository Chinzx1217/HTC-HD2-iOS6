#!/usr/bin/env python3
"""Make a bare HFS+/HFSX image whose volume exactly fills the file.

The Leo kernel's FAT root locator (fat_locator.c hfs_header) requires
blockSize * totalBlocks == file size, with valid primary (offset 1024) and
alternate (size - 1024) volume headers, clean (0x100) and nonjournaled.
hdiutil leaves the partition 4096 bytes larger than the volume, so the
alternate header lands outside the volume. This tool, given a dd copy of the
partition:
  1. reads the primary header and the allocation bitmap;
  2. requires the volume's last allocation block to be free (else aborts);
  3. marks it allocated, decrements freeBlocks;
  4. writes the primary header copy as the alternate header at volume-1024;
  5. truncates the file to blockSize * totalBlocks.
Usage: hfs_fit.py <partition-copy>   (modified in place)
"""
import struct
import sys


def main(path):
    with open(path, "r+b") as f:
        f.seek(1024)
        hdr = bytearray(f.read(512))
        sig, ver, attrs = struct.unpack_from(">2sHI", hdr, 0)
        jib = struct.unpack_from(">I", hdr, 12)[0]
        bs, tb, free = struct.unpack_from(">III", hdr, 40)
        if sig not in (b"H+", b"HX") or attrs & 0x2000 or not attrs & 0x100:
            raise SystemExit("not a clean nonjournaled HFS+/HFSX volume")
        if jib:
            # disableJournal clears the journaled bit but leaves the field;
            # the locator requires 0 and HFS ignores it once the bit is clear.
            print("clearing stale journalInfoBlock %d" % jib)
            struct.pack_into(">I", hdr, 12, 0)
        vol = bs * tb
        f.seek(0, 2)
        size = f.tell()
        if size < vol:
            raise SystemExit("file smaller than the volume")
        # allocation file fork: extents at 112+16, 8 x (start, count)
        ext = [struct.unpack_from(">II", hdr, 128 + 8 * i) for i in range(8)]
        last = tb - 1
        byte_off = last >> 3
        blk = byte_off // bs
        for start, count in ext:
            if blk < count:
                loc = (start + blk) * bs + byte_off % bs
                break
            blk -= count
        else:
            raise SystemExit("bitmap byte not in the first 8 extents")
        f.seek(loc)
        b = f.read(1)[0]
        mask = 0x80 >> (last & 7)
        print("volume=%d file=%d last block %d bitmap byte %#x bit %s" %
              (vol, size, last, b, "set" if b & mask else "clear"))
        reserved = False
        if b & mask:
            # HFS marks the last block used as the alternate-header reservation.
            # Accept that only when it is untouched (all zero) and the block
            # before it is free, i.e. it cannot be the tail of a file extent.
            f.seek(last * bs)
            untouched = not any(f.read(bs))
            prev = last - 1
            pb_off = prev >> 3
            pblk = pb_off // bs
            for start, count in ext:
                if pblk < count:
                    f.seek((start + pblk) * bs + pb_off % bs)
                    break
                pblk -= count
            prev_free = not (f.read(1)[0] & (0x80 >> (prev & 7)))
            if not (untouched and prev_free):
                raise SystemExit("last allocation block is in use; refusing to overwrite")
            reserved = True
            print("last block is the HFS reservation (zero, previous block free)")
        else:
            f.seek(loc)
            f.write(bytes([b | mask]))
            struct.pack_into(">I", hdr, 48, free - 1)
        f.seek(1024)
        f.write(hdr)
        f.seek(vol - 1024)
        f.write(hdr)
        f.truncate(vol)
    print("fitted: size=%d freeBlocks %d -> %d" % (vol, free, free if reserved else free - 1))


if __name__ == "__main__":
    main(sys.argv[1])
