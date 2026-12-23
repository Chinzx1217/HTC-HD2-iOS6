#!/usr/bin/env python3
"""Decode an HD2 SD boot log (BOOTLOG8.BIN, LEOLOG01/LEOREC01).

Prints every record payload in sequence order. With -t, each record is
prefixed by its write time in seconds since the logger started (derived from
the first BOOTOBS M=0 record: NS - ELAPSED). Console text is spooled, so a
record's time is when the worker flushed it (normally within ~0.2 s).

Usage: bootlog_decode.py [-t] BOOTLOG8.BIN
"""
import re
import struct
import sys


def records(data):
    out = []
    for i in range(1, len(data) // 512):
        s = data[i * 512:(i + 1) * 512]
        if s[:8] != b"LEOREC01":
            continue
        seq, = struct.unpack_from("<Q", s, 16)
        ns, n, dropped = struct.unpack_from("<QII", s, 40)
        if not 0 < n <= 436:
            continue
        out.append((seq, ns, dropped, s[72:72 + n].decode("latin-1")))
    out.sort()
    return out


def main(argv):
    timed = "-t" in argv
    path = [a for a in argv if a != "-t"][0]
    recs = records(open(path, "rb").read())
    start = None
    for _, ns, _, text in recs:
        m = re.search(r"BOOTOBS M=0 PART=1 .*?NS=(\d+) .*?ELAPSED=(\d+)", text)
        if m:
            start = int(m.group(1)) - int(m.group(2))
            break
    for _, ns, dropped, text in recs:
        prefix = ""
        if timed:
            prefix = "[%8.2f] " % ((ns - start) / 1e9) if start else "[%d] " % ns
            if dropped:
                prefix += "(dropped=%d) " % dropped
        sys.stdout.write(prefix + text.replace("\n", "\n" + " " * len(prefix)).rstrip(" "))
        if not text.endswith("\n"):
            sys.stdout.write("\n")


if __name__ == "__main__":
    main(sys.argv[1:])
