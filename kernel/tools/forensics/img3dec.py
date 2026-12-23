#!/usr/bin/env python3
"""Decrypt an IMG3 file with a published IV/key and unpack an LZSS kernelcache.

Usage: img3dec.py <in.img3> <out> --iv HEX --key HEX [--lzss]

AES-CBC runs through the system `openssl` (no extra packages). The output is
proprietary when the input is; write it outside git.
"""
import argparse
import struct
import subprocess
import sys


def img3_tags(data):
    magic, full, size, sig_area, ident = struct.unpack_from("<4sIIII", data, 0)
    if magic != b"3gmI":
        raise SystemExit("not an IMG3 file")
    off = 20
    while off + 12 <= len(data):
        tag, tsize, dsize = struct.unpack_from("<4sII", data, off)
        if tsize < 12:
            break
        # Encryption covers the tag's padded payload; callers trim to dsize.
        yield tag[::-1].decode("latin-1"), (data[off + 12:off + tsize], dsize)
        off += tsize


def aes_cbc_decrypt(buf, iv, key):
    bits = len(key) * 4
    whole = len(buf) - len(buf) % 16
    out = subprocess.run(["openssl", "enc", "-d", "-aes-%d-cbc" % bits, "-nopad", "-K", key, "-iv", iv],
                         input=buf[:whole], capture_output=True, check=True).stdout
    return out + buf[whole:]


def lzss_decompress(src, out_len):
    """Apple 'complzss' LZSS: 4096-byte ring, threshold 2, fill ' ', start N-F."""
    N, F, THRESHOLD = 4096, 18, 2
    ring = bytearray(b" " * (N - F)) + bytearray(F)
    r = N - F
    out = bytearray()
    i = flags = 0
    while i < len(src) and len(out) < out_len:
        flags >>= 1
        if not flags & 0x100:
            flags = src[i] | 0xFF00
            i += 1
            if i >= len(src):
                break
        if flags & 1:
            c = src[i]; i += 1
            out.append(c); ring[r] = c; r = (r + 1) & (N - 1)
        else:
            if i + 1 >= len(src):
                break
            a, b = src[i], src[i + 1]; i += 2
            pos = a | ((b & 0xF0) << 4)
            length = (b & 0x0F) + THRESHOLD
            for k in range(length + 1):
                c = ring[(pos + k) & (N - 1)]
                out.append(c); ring[r] = c; r = (r + 1) & (N - 1)
    return bytes(out[:out_len])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("inp"); ap.add_argument("out")
    ap.add_argument("--iv", required=True); ap.add_argument("--key", required=True)
    ap.add_argument("--lzss", action="store_true")
    a = ap.parse_args()
    data = open(a.inp, "rb").read()
    tags = dict(img3_tags(data))
    if "DATA" not in tags:
        raise SystemExit("no DATA tag")
    padded, dsize = tags["DATA"]
    plain = aes_cbc_decrypt(padded, a.iv, a.key)[:dsize]
    if a.lzss:
        magic, kind, adler, out_len, in_len = struct.unpack_from(">4s4sIII", plain, 0)
        if magic != b"comp" or kind != b"lzss":
            raise SystemExit("decrypted payload is not complzss (wrong key?)")
        plain = lzss_decompress(plain[0x180:0x180 + in_len], out_len)
        if len(plain) != out_len:
            raise SystemExit("short LZSS output")
    open(a.out, "wb").write(plain)
    print("%s: %d bytes, head %s" % (a.out, len(plain), plain[:8].hex()))


if __name__ == "__main__":
    sys.exit(main())
