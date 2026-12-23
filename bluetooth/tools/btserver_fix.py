#!/usr/bin/env python3
"""BTServer start-up hang fix, as an in-place ROOTFS delta.

  btserver_fix.py [ROOTFS.HFS] [OUT_DIR]

/usr/sbin/BTServer reduces mach_timebase_info numer/denom with a subtract-free
Euclid loop (0xe3534: cmp r0,r5 ; bhi -> a %= b ; else swap). With numer ==
denom (this kernel: 1/1; a real iPhone: 125/3) it swaps for ever, at 100 % CPU.
One byte: bhi (03 d8) -> bhs (03 d2) at VM 0xe3536, then the code signature
page hashes are redone with the port author's legacy_sign.rehash_existing.
The image is only read; ROOTFS-DELTA.json / ROOTFS-INVERSE.json are written.
Defaults: RUN55/BOOT/ios6/ROOTFS.HFS, work/bt-rootfs/out/btserver-fix.
"""
import importlib.util
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
TOOLS = ROOT / 'work' / 'wifi-panel' / 'tools'
sys.path.insert(0, str(TOOLS))


def module(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


import hfs  # noqa: E402
rp = module('rootfs_patch', TOOLS / 'rootfs_patch.py')
wb = module('wifi_build', TOOLS / 'build.py')

if __name__ == '__main__':
    image = sys.argv[1] if len(sys.argv) > 1 else ROOT / 'RUN55' / 'BOOT' / 'ios6' / 'ROOTFS.HFS'
    out = Path(sys.argv[2]) if len(sys.argv) > 2 else HERE.parent / 'out' / 'btserver-fix'
    data = bytearray(hfs.Volume(str(image)).read_file('/usr/sbin/BTServer'))
    if struct.unpack_from('<I', data, 0)[0] != 0xfeedface:
        raise SystemExit('BTServer is not a thin Mach-O')
    # __TEXT: vmaddr -> file offset
    off, n = 28, struct.unpack_from('<I', data, 16)[0]
    file_off = None
    for _ in range(n):
        cmd, size = struct.unpack_from('<II', data, off)
        if cmd == 1 and data[off + 8:off + 24].rstrip(b'\0') == b'__TEXT':
            vmaddr, _vmsize, fileoff = struct.unpack_from('<III', data, off + 24)
            file_off = 0xe3534 - vmaddr + fileoff
        off += size
    if file_off is None:
        raise SystemExit('no __TEXT')
    if bytes(data[file_off:file_off + 4]) == b'\xa8\x42\x03\xd2':
        raise SystemExit('already fixed')
    if bytes(data[file_off:file_off + 4]) != b'\xa8\x42\x03\xd8':
        raise SystemExit('unexpected bytes at 0xe3534: %s' % bytes(data[file_off:file_off + 4]).hex())
    data[file_off + 3] = 0xd2
    fixed = wb.legacy.rehash_existing(bytes(data))
    info = wb.legacy.verify_legacy(fixed)
    if len(fixed) != len(data):
        raise SystemExit('size changed')
    print('BTServer: patched at file offset 0x%x, signature rehashed, identifier %s' % (file_off + 2, info.get('identifier')))
    stage = out / 'stage'
    stage.mkdir(parents=True, exist_ok=True)
    for p in stage.iterdir():
        p.unlink()
    (stage / 'BTServer').write_bytes(fixed)
    rp.BUNDLE = '/usr/sbin'
    rp.plan(image, stage, out)
