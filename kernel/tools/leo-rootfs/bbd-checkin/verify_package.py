#!/usr/bin/env python3
"""Verify the detached MAGLDR/microSD package against its manifest."""
from pathlib import Path
import argparse
import hashlib
import json
import struct
import zlib

def digest(p):
    h=hashlib.sha256()
    with p.open('rb') as f:
        for b in iter(lambda:f.read(1024*1024),b''):h.update(b)
    return h.hexdigest()

def verify(p):
    m=json.loads((p/'BUILD-MANIFEST.json').read_text())
    for name,want in m['files_sha256'].items():
        assert digest(p/name)==want,'file checksum: '+name
    boot=m.get('boot_directory','XNU6')
    assert (p/boot/'startup.txt').read_text().splitlines()==[
        'set mtype 2524','set KERNEL zImage','set cmdline "-v"','boot']
    b=(p/boot/'zImage').read_bytes()
    assert struct.unpack_from('<III',b,0x24)==(0x016f2818,0,len(b))
    start=m['kernel_embedding']['offset'];size=m['kernel_embedding']['length']
    assert hashlib.sha256(b[start:start+size]).hexdigest()==m['kernel_sha256']
    log=(p/'IOS7/BOOTLOG8.BIN').read_bytes();h=log[:512]
    assert len(log)==1048576 and h[:8]==b'LEOLOG01'
    assert struct.unpack_from('<IIQII',h,8)==(1,512,1048576,512,2047)
    assert h[32:48] in b and struct.unpack_from('<I',h,508)[0]==zlib.crc32(h[:508])
    assert log[512:]==bytes(len(log)-512),'log must be fresh'
    root=p/'IOS6/ROOTFS.HFS'
    with root.open('rb') as f:
        for off in (1024,root.stat().st_size-1024):
            f.seek(off);h=f.read(512)
            assert h[:4]==b'HX\x00\x05'
            attrs=struct.unpack_from('>I',h,4)[0]
            assert attrs&0x100 and not attrs&0x6000 and struct.unpack_from('>I',h,12)[0]==0
            block,count=struct.unpack_from('>II',h,40)
            assert block*count==root.stat().st_size
    assert m['hardware_tested'] is False
    print('Package checksums, MAGLDR, embedded kernel, logger and both HFSX headers: PASS')

if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('package',type=Path)
    verify(ap.parse_args().package)
