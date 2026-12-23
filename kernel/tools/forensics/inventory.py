#!/usr/bin/env python3
"""Static inventory of a reference tree (nothing is executed).

For every regular file: path, size, sha256, a format guess (magic bytes and
`file`), Mach-O/ELF architecture, an Apple-vs-custom classification hint, and
HTC Leo / QSD8250 markers (MMIO constants, machine type, project strings).

Usage: inventory.py <root> <out.json> [--summary out.txt]

The JSON may describe proprietary files; keep it with the private material.
"""
import hashlib
import json
import os
import struct
import subprocess
import sys

# Markers with the source that makes them meaningful.
MARKERS_U32 = {
    0xAA200000: "MDP base (cLK target/htcleo/platform.c:22)",
    0x11800000: "EBI1/cLK BASE_ADDR",
    0x11808000: "cLK KERNEL_ADDR",
    0x11800100: "cLK TAGS_ADDR",
    0x03800000: "legacy Linux MSM_FB_BASE",
    0x02A00000: "SPL/cLK framebuffer",
    0x000009DC: "machine type 2524",
    0xA0400000: "SDCC2 (qcom-qsd8250.dtsi)",
    0xAC000000: "VIC",
    0xAC100000: "GPT/timer",
    0xA9000000: "GPIO",
    0xA9900000: "I2C0",
    0x484F454C: "'LEOH' (our reconstructed handoff magic)",
    0x46584E55: "IOS7_LEO_FUNCTIONAL_MAGIC",
    0x54410001: "ATAG_CORE",
    0x54410009: "ATAG_CMDLINE",
    0x4C47414D: "cLK MAGL tag",
}
MARKERS_STR = [
    b"htcleo", b"HTC Leo", b"qsd8250", b"QSD8250", b"ios7lab", b"IOS7Leo", b"ios7leo",
    b"leo_", b"MAGLDR", b"magldr", b"GenericBooter", b"cLK", b"Darwin Kernel Version",
    b"xnu-", b"BOOTLOG", b"ROOTFS", b"rd=", b"ios7lab-leo-handoff", b"boot-args",
    b"SpringBoard", b"backboardd", b"launchd", b"IOHID", b"Multitouch", b"Type2A",
    b"synaptics", b"Synaptics", b"cypress", b"Cypress", b"tps65023", b"microp",
]
APPLE_HINTS = [b"Apple Inc.", b"com.apple.", b"Apple Computer", b"APPLE_LICENSE",
               b"Copyright (c) 20", b"iPhone OS", b"iOS"]


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def magic_kind(head):
    if head[:4] in (b"\xfe\xed\xfa\xce", b"\xce\xfa\xed\xfe"):
        return "mach-o-32"
    if head[:4] in (b"\xfe\xed\xfa\xcf", b"\xcf\xfa\xed\xfe"):
        return "mach-o-64"
    if head[:4] in (b"\xca\xfe\xba\xbe",):
        return "mach-o-fat/java"
    if head[:4] == b"\x7fELF":
        return "elf"
    if head[:4] == b"3gmI":
        return "img3"
    if head[:8] == b"ANDROID!":
        return "android-boot-img"
    if head[:4] == b"\xd0\x0d\xfe\xed":
        return "fdt"
    if head[36:40] == b"\x18\x28\x6f\x01":
        return "linux-zimage"
    if head[:2] == b"\x1f\x8b":
        return "gzip"
    if head[:4] == b"PK\x03\x04":
        return "zip"
    if head[:6] == b"bplist":
        return "bplist"
    if head[:5] == b"<?xml":
        return "xml"
    if head[1024:1026] in (b"H+", b"HX"):
        return "hfs+"
    if head[:8] == b"encrcdsa":
        return "filevault-encrcdsa"
    if head[:4] == b"comp":
        return "lzss-comp"
    return None


def macho_arch(head):
    try:
        magic, cputype, cpusub = struct.unpack_from("<III", head, 0)
    except struct.error:
        return None
    if magic != 0xFEEDFACE:
        return None
    return {12: "arm"}.get(cputype, str(cputype)) + "/sub%d" % cpusub


def scan(data):
    found = {}
    for m in MARKERS_STR:
        n = data.count(m)
        if n:
            found[m.decode()] = n
    u32 = {}
    for v, why in MARKERS_U32.items():
        n = data.count(struct.pack("<I", v))
        if n:
            u32["%#010x" % v] = [n, why]
    apple = [h.decode() for h in APPLE_HINTS if h in data]
    return found, u32, apple


def main(argv):
    if len(argv) < 3:
        print(__doc__, file=sys.stderr)
        return 2
    root, out = argv[1], argv[2]
    items = []
    for dirpath, _, files in os.walk(root):
        for name in sorted(files):
            p = os.path.join(dirpath, name)
            if os.path.islink(p) or not os.path.isfile(p):
                continue
            rel = os.path.relpath(p, root)
            size = os.path.getsize(p)
            with open(p, "rb") as f:
                head = f.read(4096)
            ft = subprocess.run(["file", "-b", p], capture_output=True, text=True).stdout.strip()
            entry = {"path": rel, "size": size, "sha256": sha256(p), "magic": magic_kind(head),
                     "file": ft[:200], "macho_arch": macho_arch(head)}
            if size <= 64 * 1024 * 1024:
                data = open(p, "rb").read()
                entry["strings"], entry["u32_markers"], entry["apple_hints"] = scan(data)
            items.append(entry)
    json.dump(items, open(out, "w"), indent=1)
    if len(argv) == 5 and argv[3] == "--summary":
        with open(argv[4], "w") as f:
            for e in sorted(items, key=lambda e: e["path"]):
                f.write("%-60s %10d %s %-20s %s\n" % (e["path"][:60], e["size"], e["sha256"][:16],
                                                      e["magic"] or "-", e["file"][:60]))
    print("inventory: %d files -> %s" % (len(items), out))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
