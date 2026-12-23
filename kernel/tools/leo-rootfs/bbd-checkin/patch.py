#!/usr/bin/env python3
"""Version-bound, length-preserving backboardd patch and legacy ad hoc refresh."""
import argparse
import hashlib
import json
from pathlib import Path
import struct

ORIGINAL_SHA256='aacf70a38fa9d1615f46e538088a076ccbf0653a08d4e7a62811764fb513f8f7'

def signature(data):
    off=28; sig=None
    for _ in range(struct.unpack_from('<I',data,16)[0]):
        cmd,size=struct.unpack_from('<II',data,off)
        if cmd==0x1d:sig=struct.unpack_from('<II',data,off+8)
        off+=size
    if sig!=(0x50a40,2816):raise ValueError('unexpected signature layout')
    so,ss=sig
    magic,length,count=struct.unpack_from('>III',data,so)
    if magic!=0xfade0cc0 or length>ss:raise ValueError('invalid SuperBlob')
    blobs={}
    for i in range(count):
        slot,bo=struct.unpack_from('>II',data,so+12+i*8)
        bl=struct.unpack_from('>I',data,so+bo+4)[0]
        if bo+bl>length:raise ValueError('signature blob out of range')
        blobs[slot]=(so+bo,data[so+bo:so+bo+bl])
    cd=blobs[0][1]
    cm,cl,ver,flags,ho,io,ns,nc,limit=struct.unpack_from('>9I',cd)
    if (cm,ver,flags,ns,nc,limit,cd[36],cd[37],cd[39])!=(0xfade0c02,0x20100,2,5,81,so,20,1,12):
        raise ValueError('unexpected legacy CodeDirectory')
    if cd[io:cd.index(0,io)]!=b'com.apple.backboardd':raise ValueError('wrong identifier')
    if blobs[0x10000][1]!=struct.pack('>II',0xfade0b01,8):raise ValueError('CMS must remain empty/ad hoc')
    return blobs,ho,nc,limit

def verify_signature(data):
    blobs,ho,nc,limit=signature(data);cd=blobs[0][1]
    for i in range(nc):
        want=hashlib.sha1(data[i*4096:min((i+1)*4096,limit)]).digest()
        if cd[ho+i*20:ho+(i+1)*20]!=want:raise ValueError('code hash mismatch at page '+str(i))
    for slot in (2,5):
        if cd[ho-slot*20:ho-(slot-1)*20]!=hashlib.sha1(blobs[slot][1]).digest():
            raise ValueError('special slot mismatch')

def thumb_bl(source,target):
    delta=target-source-4
    if delta&1 or not -(1<<24)<=delta<(1<<24):raise ValueError('invalid Thumb branch')
    u=delta&0x1ffffff;s=(u>>24)&1;i1=(u>>23)&1;i2=(u>>22)&1
    return struct.pack('<HH',0xf000|(s<<10)|((u>>12)&0x3ff),
                       0xd000|((1^(i1^s))<<13)|((1^(i2^s))<<11)|((u>>1)&0x7ff))

def patch(original,payload):
    if hashlib.sha256(original).hexdigest()!=ORIGINAL_SHA256:raise ValueError('wrong original binary; refusing patch')
    if not payload or len(payload)>460:raise ValueError('payload exceeds RX padding')
    if any(original[0x115c:0x1328]):raise ValueError('RX padding occupied')
    if original[0x2608c:0x26090]!=bytes.fromhex('f8f770fa'):raise ValueError('wrong original helper call')
    verify_signature(original)
    out=bytearray(original);out[0x115c:0x115c+len(payload)]=payload
    out[0x2608c:0x26090]=thumb_bl(0x2708c,0x215c)
    blobs,ho,nc,limit=signature(out);cdpos=blobs[0][0]
    for i in range(nc):
        out[cdpos+ho+i*20:cdpos+ho+(i+1)*20]=hashlib.sha1(out[i*4096:min((i+1)*4096,limit)]).digest()
    verify_signature(out)
    for slot in (2,5,0x10000):
        if signature(original)[0][slot][1]!=signature(out)[0][slot][1]:raise ValueError('changed protected signature slot')
    return bytes(out)

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('original',type=Path);ap.add_argument('payload',type=Path);ap.add_argument('output',type=Path)
    a=ap.parse_args();original=a.original.read_bytes();payload=a.payload.read_bytes();result=patch(original,payload)
    with a.output.open('xb') as f:f.write(result)
    a.output.chmod(0o755)
    print(json.dumps({'original_sha256':ORIGINAL_SHA256,'patched_sha256':hashlib.sha256(result).hexdigest(),
                      'length':len(result),'hook_file_offset':'0x2608c','payload_file_offset':'0x115c',
                      'payload_size':len(payload),'signature':'ad hoc v0x20100 SHA-1; exact slots retained'},indent=2))

if __name__=='__main__':main()
