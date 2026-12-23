#!/usr/bin/env python3
"""Rewrite every HFS-compressed (decmpfs) file under a mounted volume uncompressed.

The Leo kernel has no decmpfs decompressor (AppleFSCompression is not built
in), so iOS files stored with HFS compression (com.apple.decmpfs type 3/4)
cannot be read on the HD2 ("tried to access a compressed file of unregistered
type 3"). macOS reads them transparently; rewriting the bytes in place clears
UF_COMPRESSED while keeping the inode, owner, group and mode.

Usage (volume mounted read-write, e.g. hdiutil attach -owners off):
    hfs_decompress.py <mountpoint>
Each file is re-read and compared (sha256) after the rewrite.
"""
import hashlib
import os
import stat
import sys

UF_COMPRESSED = 0x20


def main(root):
    ok = fail = 0
    for dirpath, dirnames, filenames in os.walk(root):
        for name in filenames:
            path = os.path.join(dirpath, name)
            try:
                st = os.lstat(path)
                if not stat.S_ISREG(st.st_mode) or not (st.st_flags & UF_COMPRESSED):
                    continue
                data = open(path, "rb").read()
                digest = hashlib.sha256(data).digest()
                with open(path, "r+b") as f:
                    f.seek(0)
                    f.write(data)
                    f.truncate()
                if (hashlib.sha256(open(path, "rb").read()).digest() != digest or
                        os.lstat(path).st_flags & UF_COMPRESSED):
                    raise RuntimeError("verification failed")
                ok += 1
            except Exception as error:  # report and continue
                fail += 1
                print("ERR", path, error)
    print("decompressed %d, failed %d" % (ok, fail))
    return 1 if fail else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1]))
