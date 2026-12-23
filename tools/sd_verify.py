#!/usr/bin/env python3
"""Compare files on the phone's SD card (MAGLDR USB mass storage) with what
they should hold, reading the card itself and not the Windows file cache.

  sd_verify.py DRIVE [--rootfs] [--fix]

Kernels: DRIVE\\XNU6P\\zImage, XNUNEW\\zImage, XNUSAFE\\zImage against the files
in work\\deliver. --rootfs also compares DRIVE\\ios6\\ROOTFS.HFS against
RUN55\\BOOT\\ios6\\ROOTFS.HFS with the Wi-Fi panel delta laid over it (slow:
1.7 GiB over USB). Reads are unbuffered (FILE_FLAG_NO_BUFFERING). Reports the
512-byte sectors that differ. --fix rewrites only those sectors in place
(unbuffered, write-through) and reads them back; nothing else is touched.
"""
import ctypes
import json
import os
import sys
import time
from ctypes import wintypes

HERE = os.path.dirname(os.path.abspath(__file__))
WORK = os.path.dirname(HERE)
ROOT = os.path.dirname(WORK)
K = ctypes.WinDLL('kernel32', use_last_error=True)
K.CreateFileW.restype = wintypes.HANDLE
K.CreateFileW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD, ctypes.c_void_p, wintypes.DWORD,
                          wintypes.DWORD, wintypes.HANDLE]
K.ReadFile.argtypes = [wintypes.HANDLE, ctypes.c_void_p, wintypes.DWORD, ctypes.POINTER(wintypes.DWORD), ctypes.c_void_p]
K.WriteFile.argtypes = [wintypes.HANDLE, ctypes.c_void_p, wintypes.DWORD, ctypes.POINTER(wintypes.DWORD), ctypes.c_void_p]
K.SetFilePointerEx.argtypes = [wintypes.HANDLE, ctypes.c_longlong, ctypes.POINTER(ctypes.c_longlong), wintypes.DWORD]
K.VirtualAlloc.restype = ctypes.c_void_p
K.VirtualAlloc.argtypes = [ctypes.c_void_p, ctypes.c_size_t, wintypes.DWORD, wintypes.DWORD]
K.CloseHandle.argtypes = [wintypes.HANDLE]
K.FlushFileBuffers.argtypes = [wintypes.HANDLE]
CHUNK = 1 << 20
BUF = K.VirtualAlloc(None, CHUNK, 0x3000, 0x04)      # page aligned, as unbuffered I/O needs
INVALID = wintypes.HANDLE(-1).value


class Raw:
    def __init__(self, path, write=False):
        access = 0x80000000 | (0x40000000 if write else 0)
        flags = 0x20000000 | (0x80000000 if write else 0) | 0x08000000   # NO_BUFFERING [| WRITE_THROUGH] | SEQUENTIAL
        self.h = K.CreateFileW(path, access, 1, None, 3, flags, None)
        if self.h == INVALID or self.h is None:
            raise OSError(ctypes.get_last_error(), 'open ' + path)

    def read(self, offset, n):                       # offset, n: multiples of 512
        K.SetFilePointerEx(self.h, offset, None, 0)
        got = wintypes.DWORD(0)
        if not K.ReadFile(self.h, BUF, n, ctypes.byref(got), None):
            raise OSError(ctypes.get_last_error(), 'read at %d' % offset)
        return ctypes.string_at(BUF, got.value)

    def write(self, offset, data):
        K.SetFilePointerEx(self.h, offset, None, 0)
        ctypes.memmove(BUF, data, len(data))
        done = wintypes.DWORD(0)
        if not K.WriteFile(self.h, BUF, len(data), ctypes.byref(done), None) or done.value != len(data):
            raise OSError(ctypes.get_last_error(), 'write at %d' % offset)

    def close(self):
        K.CloseHandle(self.h)


def compare(card, size, expected, label):
    """expected(offset, n) -> bytes. Returns the list of differing sector offsets."""
    raw, bad, t0, pos = Raw(card), [], time.time(), 0
    while pos < size:
        n = min(CHUNK, (size - pos + 511) & ~511)
        got = raw.read(pos, n)
        want = expected(pos, len(got))
        if got[:len(want)] != want:
            for s in range(0, len(want), 512):
                if got[s:s + 512] != want[s:s + 512]:
                    bad.append(pos + s)
        pos += n
        if pos % (64 << 20) == 0:
            print('  %s %d MiB, %d bad sectors, %.1f MiB/s' % (label, pos >> 20, len(bad), (pos >> 20) / max(time.time() - t0, 0.1)), flush=True)
    raw.close()
    print('%s: %d bytes, %d differing sectors%s' % (label, size, len(bad), (' first at ' + ', '.join(map(str, bad[:8]))) if bad else ''), flush=True)
    return bad


def fix(card, bad, expected):
    raw = Raw(card, write=True)
    for off in bad:
        raw.write(off, expected(off, 512).ljust(512, b'\0'))
    K.FlushFileBuffers(raw.h)
    raw.close()
    raw, left = Raw(card), []
    for off in bad:
        if raw.read(off, 512)[:len(expected(off, 512))] != expected(off, 512):
            left.append(off)
    raw.close()
    print('  rewritten %d sectors, still wrong: %d' % (len(bad), len(left)), flush=True)
    return left


def file_source(path):
    data = open(path, 'rb').read()
    return len(data), (lambda off, n: data[off:off + n])


def rootfs_source():
    base = os.path.join(ROOT, 'RUN55', 'BOOT', 'ios6', 'ROOTFS.HFS')
    delta = json.load(open(os.path.join(WORK, 'wifi-panel', 'out', 'panel-iokit', 'rootfs-delta', 'ROOTFS-DELTA.json')))
    patches = sorted((p['offset'], bytes.fromhex(p['new'])) for p in delta['patches'])
    f = open(base, 'rb')

    def expected(off, n):
        f.seek(off)
        data = bytearray(f.read(n))
        for o, new in patches:
            if o + len(new) <= off:
                continue
            if o >= off + n:
                break
            lo, hi = max(o, off), min(o + len(new), off + n)
            data[lo - off:hi - off] = new[lo - o:hi - o]
        return bytes(data)
    return os.path.getsize(base), expected


def main(argv):
    drive = argv[1].rstrip('\\') + '\\'
    jobs = [('XNU6P\\zImage', os.path.join(WORK, 'deliver', 'USB3-LOGO', 'XNU6P', 'zImage')),
            ('XNUNEW\\zImage', os.path.join(WORK, 'deliver', 'USB5-WIFI', 'XNUNEW', 'zImage.8m')),
            ('XNUSAFE\\zImage', os.path.join(WORK, 'deliver', 'FINAL-1222', 'zImage'))]
    total = 0
    for inner, local in jobs:
        card = drive + inner
        if not os.path.exists(card):
            print(inner, 'not on the card')
            continue
        size, expected = file_source(local)
        if os.path.getsize(card) != size:
            print('%s: size %d, expected %d' % (inner, os.path.getsize(card), size))
            total += 1
            continue
        bad = compare(card, size, expected, inner)
        if bad and '--fix' in argv:
            bad = fix(card, bad, expected)
        total += len(bad)
    if '--rootfs' in argv:
        card = drive + 'ios6\\ROOTFS.HFS'
        size, expected = rootfs_source()
        if os.path.getsize(card) != size:
            print('ROOTFS.HFS: size %d, expected %d' % (os.path.getsize(card), size))
            total += 1
        else:
            bad = compare(card, size, expected, 'ios6\\ROOTFS.HFS')
            if bad and '--fix' in argv:
                bad = fix(card, bad, expected)
            total += len(bad)
    print('RESULT: %s' % ('all equal' if not total else '%d problems' % total))


if __name__ == '__main__':
    main(sys.argv)
