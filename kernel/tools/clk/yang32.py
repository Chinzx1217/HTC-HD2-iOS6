#!/usr/bin/env python3
"""Byte-exact re-implementation of yang v1.1 (htc-flasher src/yang.c, GPL-3,
Pau Oliva Fora) as it behaves when built 32-bit (`-m32`, as its Makefile does).

yang's on-disk structures use `unsigned long`; on a 64-bit host they become
8 bytes and the output is wrong. This script fixes every field at its 32-bit
size. Layout produced:

  "R000FF\\n" + "XDA-Developers! "
  then the DBH stream cut into blocks of `blockLen` bytes, each written as
      u32 len, u32 signLen(128), u8 flag(1), data[len], 128 zero bytes
  then a final block: u32 0, u32 128, u8 2, 128 zero bytes.
  The DBH stream is: magicHeader (8 x u32: 'H','T','C','I','M','A','G','E')
  + HTCIMAGEHEADER (device[32], types[32] u32, offsets[32] u32,
  lengths[32] u32, CID[32], version[16], language[16]) + section payloads.

Usage: yang32.py -F out.nbh -f a.nb[,b.nb] -t 0x400[,..] -s 64 -d DEV -c CID -v VER -l LANG
"""
import argparse
import struct
import sys


def strncpy(s, n):
    b = s.encode("latin-1")[:n]
    return b + b"\0" * (n - len(b))


def build(files, types, chunk, device, cid, version, language):
    if len(files) != len(types):
        raise SystemExit("section types and input files differ in count")
    block_len = {64: 0x10000, 1024: 0x100000}[chunk]
    sign_len = 128
    magic = struct.pack("<8I", *map(ord, "HTCIMAGE"))
    payloads = [open(f, "rb").read() for f in files]
    t = [0] * 32
    o = [0] * 32
    ln = [0] * 32
    off = len(magic) + 32 + 3 * 32 * 4 + 32 + 16 + 16
    for i, p in enumerate(payloads):
        t[i], o[i], ln[i] = types[i], off, len(p)
        off += len(p)
    header = (strncpy(device, 32) + struct.pack("<32I", *t) + struct.pack("<32I", *o) +
              struct.pack("<32I", *ln) + strncpy(cid, 32) + strncpy(version, 16) +
              strncpy(language, 16))
    dbh = magic + header + b"".join(payloads)
    out = bytearray(b"R000FF\n" + b"XDA-Developers! ")
    pos = 0
    while True:  # do { ... } while (totalwrite < totalsize)
        n = min(block_len, len(dbh) - pos)
        out += struct.pack("<IIB", n, sign_len, 1) + dbh[pos:pos + n] + bytes(sign_len)
        pos += n
        if pos >= len(dbh):
            break
    out += struct.pack("<IIB", 0, sign_len, 2) + bytes(sign_len)
    return bytes(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("-F", required=True); ap.add_argument("-f", required=True)
    ap.add_argument("-t", required=True); ap.add_argument("-s", type=int, required=True)
    ap.add_argument("-d", required=True); ap.add_argument("-c", required=True)
    ap.add_argument("-v", required=True); ap.add_argument("-l", required=True)
    a = ap.parse_args()
    data = build(a.f.split(","), [int(x, 16) for x in a.t.split(",")], a.s, a.d, a.c, a.v, a.l)
    open(a.F, "wb").write(data)
    print("%s: %d bytes" % (a.F, len(data)))


if __name__ == "__main__":
    sys.exit(main())
