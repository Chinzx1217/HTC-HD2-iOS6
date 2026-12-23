#!/usr/bin/env python3
"""Publish native InterfaceNamer state when IONetworkStack is absent.
Only the missing-stack diagnostic call becomes the existing updateStore call.
Actual QUIET/TIMEOUT timestamps, networking, permissions and Apple code remain
otherwise unchanged. Exact run20 configd only; existing legacy ad hoc SHA-1.
"""
import argparse,hashlib,json,struct
from pathlib import Path
INPUT_SHA256='79ba13d65b96a0d884abccfdfec707c49ff34ad0f032851bca43a747d0ae0e0d'
HOOK_OFFSET=0xe30c
HOOK_VM=0xf30c
UPDATE_STORE_VM=0x1037c
ORIGINAL_CALL=bytes.fromhex('15f042ec')
def thumb_bl(source,target):
 delta=target-source-4
 if delta&1 or not -(1<<24)<=delta<(1<<24):raise ValueError('invalid Thumb branch')
 u=delta&0x1ffffff;s=u>>24&1;i1=u>>23&1;i2=u>>22&1
 return struct.pack('<HH',0xf000|s<<10|(u>>12&1023),0xd000|(1^(i1^s))<<13|(1^(i2^s))<<11|(u>>1&2047))
def signature(data):
 if len(data)!=206192 or data[:4]!=bytes.fromhex('cefaedfe'):raise ValueError('wrong configd Mach-O')
 p=28;sig=None
 for _ in range(struct.unpack_from('<I',data,16)[0]):
  cmd,n=struct.unpack_from('<II',data,p)
  if n<8 or p+n>len(data):raise ValueError('invalid load command')
  if cmd==0x1d:sig=struct.unpack_from('<II',data,p+8)
  p+=n
 if sig!=(0x31cf0,2176):raise ValueError('unexpected signature layout')
 so,ss=sig;magic,length,count=struct.unpack_from('>III',data,so)
 if (magic,length,count)!=(0xfade0cc0,2153,4):raise ValueError('wrong signature container')
 blobs={}
 for i in range(count):
  slot,o=struct.unpack_from('>II',data,so+12+i*8);n=struct.unpack_from('>I',data,so+o+4)[0]
  if o<44 or n<8 or o+n>length or slot in blobs:raise ValueError('invalid signature slot')
  blobs[slot]=(so+o,data[so+o:so+o+n])
 if set(blobs)!={0,2,5,65536}:raise ValueError('unexpected signature slots')
 cd=blobs[0][1];cm,cl,ver,flags,ho,ident,ns,nc,limit=struct.unpack_from('>9I',cd)
 if (cm,cl,ver,flags,ho,ident,ns,nc,limit,cd[36],cd[37],cd[39])!=(0xfade0c02,1166,0x20100,2,166,48,5,50,so,20,1,12):raise ValueError('wrong legacy ad hoc CodeDirectory')
 if cd[ident:cd.index(0,ident)]!=b'com.apple.configd':raise ValueError('wrong code identifier')
 if blobs[65536][1]!=struct.pack('>II',0xfade0b01,8):raise ValueError('CMS must remain empty; no Apple signature fabrication')
 return blobs,ho,nc,limit
def verify_signature(data):
 blobs,ho,nc,limit=signature(data);cd=blobs[0][1]
 for i in range(nc):
  if cd[ho+i*20:ho+(i+1)*20]!=hashlib.sha1(data[i*4096:min((i+1)*4096,limit)]).digest():raise ValueError('code hash mismatch at page '+str(i))
 for slot in (2,5):
  if cd[ho-slot*20:ho-(slot-1)*20]!=hashlib.sha1(blobs[slot][1]).digest():raise ValueError('special slot hash mismatch')
def patch_configd(original):
 if hashlib.sha256(original).hexdigest()!=INPUT_SHA256:raise ValueError('wrong configd version; original preserved')
 verify_signature(original)
 if original[HOOK_OFFSET:HOOK_OFFSET+4]!=ORIGINAL_CALL:raise ValueError('unexpected no-stack call')
 out=bytearray(original);out[HOOK_OFFSET:HOOK_OFFSET+4]=thumb_bl(HOOK_VM,UPDATE_STORE_VM)
 before,ho,nc,limit=signature(original);page=HOOK_OFFSET//4096;pos=before[0][0]+ho+page*20
 out[pos:pos+20]=hashlib.sha1(out[page*4096:(page+1)*4096]).digest();verify_signature(out)
 after=signature(out)[0]
 for slot in (2,5,65536):
  if before[slot][1]!=after[slot][1]:raise ValueError('protected signature slot changed')
 return bytes(out)
def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('original',type=Path);p.add_argument('output',type=Path);a=p.parse_args();b=patch_configd(a.original.read_bytes())
 with a.output.open('xb') as f:f.write(b)
 a.output.chmod(0o755);print(json.dumps({'input_sha256':INPUT_SHA256,'output_sha256':hashlib.sha256(b).hexdigest(),'bytes':len(b),'hook_file_offset':hex(HOOK_OFFSET),'scope':'missing IONetworkStack branch publishes existing InterfaceNamer state; no invented terminal state/interfaces','signature':'unchanged legacy ad hoc v0x20100 SHA1, empty CMS; one page hash refreshed'},indent=2))
if __name__=='__main__':main()
