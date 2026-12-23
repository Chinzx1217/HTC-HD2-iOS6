#!/usr/bin/env python3
"""Decrypt a FileVault 'encrcdsa' v2 disk image with a known 36-byte key.

Usage: vfdecrypt.py <in.dmg> <out.dmg> <key-hex-72-chars>

The key is the published per-build root-filesystem key: 16 bytes AES-128 key
followed by 20 bytes HMAC-SHA1 key. Each chunk n is AES-128-CBC with
IV = HMAC-SHA1(hmac_key, uint32_be(n))[:16] (the vfdecrypt scheme).
Needs the 'cryptography' package. The output is proprietary when the input is;
write it outside git.
"""
import hashlib
import hmac
import struct
import sys

from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes


def main(argv):
    if len(argv) != 4:
        print(__doc__, file=sys.stderr)
        return 2
    src, dst, keyhex = argv[1], argv[2], argv[3]
    key = bytes.fromhex(keyhex)
    if len(key) != 36:
        raise SystemExit("key must be 36 bytes")
    aes_key, hmac_key = key[:16], key[16:]
    with open(src, "rb") as f:
        hdr = f.read(0x100)
        if hdr[:8] != b"encrcdsa" or struct.unpack_from(">I", hdr, 8)[0] != 2:
            raise SystemExit("not an encrcdsa v2 image")
        blocksize, datasize, dataoffset = struct.unpack_from(">IQQ", hdr, 52)
        f.seek(dataoffset)
        left, n = datasize, 0
        with open(dst, "wb") as out:
            while left > 0:
                chunk = f.read(blocksize)
                if len(chunk) != blocksize:
                    raise SystemExit("truncated image at chunk %d" % n)
                iv = hmac.new(hmac_key, struct.pack(">I", n), hashlib.sha1).digest()[:16]
                d = Cipher(algorithms.AES(aes_key), modes.CBC(iv)).decryptor()
                plain = d.update(chunk) + d.finalize()
                out.write(plain[:min(blocksize, left)])
                left -= blocksize
                n += 1
    print("%s: %d bytes in %d chunks of %d" % (dst, datasize, n, blocksize))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
