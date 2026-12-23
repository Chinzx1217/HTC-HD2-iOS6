#!/usr/bin/env python3
"""Clone pinned run20 HFSX and modify only the same-length configd fork."""
from pathlib import Path
import argparse,hashlib,json,os,shutil
from patch_configd import patch_configd,INPUT_SHA256,HOOK_OFFSET,signature
from read_hfs_member import locate
ROOT_SHA='a04c292bf6da78c50075c68343b931555d6959b891359887069282ec3b837c0a'
ROOT_SIZE=1782611968
def sha(p):
 h=hashlib.sha256()
 with Path(p).open('rb') as f:
  while b:=f.read(4<<20):h.update(b)
 return h.hexdigest()
def build(source,target,delta):
 source=Path(source);target=Path(target);delta=Path(delta)
 if target.exists() or delta.exists():raise ValueError('destination exists; refusing overwrite')
 if source.stat().st_size!=ROOT_SIZE or sha(source)!=ROOT_SHA:raise ValueError('not the pinned run20 ROOTFS')
 with source.open('rb') as f:old,physical=locate(f,INPUT_SHA256)
 new=patch_configd(old);blobs,ho,_,_=signature(old);regions=[(HOOK_OFFSET,4),(blobs[0][0]+ho+HOOK_OFFSET//4096*20,20)]
 patches=[]
 for off,n in regions:
  pos=physical(off)
  if physical(off+n-1)!=pos+n-1:raise ValueError('patch spans non-contiguous extent')
  patches.append({'offset':pos,'old':old[off:off+n].hex(),'new':new[off:off+n].hex()})
 with source.open('rb') as src,target.open('xb') as dst:shutil.copyfileobj(src,dst,4<<20)
 with target.open('r+b') as f:
  for p in patches:
   f.seek(p['offset'])
   if f.read(len(bytes.fromhex(p['old'])))!=bytes.fromhex(p['old']):raise ValueError('original byte mismatch in copied ROOTFS')
   f.seek(p['offset']);f.write(bytes.fromhex(p['new']))
  f.flush();os.fsync(f.fileno())
 with target.open('rb') as f:actual,_=locate(f,hashlib.sha256(new).hexdigest())
 if actual!=new:raise ValueError('configd readback differs')
 report={'input_sha256':ROOT_SHA,'output_sha256':sha(target),'bytes':ROOT_SIZE,'patches':patches,'configd_input_sha256':INPUT_SHA256,'configd_output_sha256':hashlib.sha256(new).hexdigest(),'scope':'one no-stack SCLog call -> existing updateStore; one SHA1 page hash; original ROOTFS untouched','signature':'existing ad hoc v0x20100 SHA1; requirements, entitlements and empty CMS unchanged'}
 with delta.open('x') as f:json.dump(report,f,indent=2);f.write('\n')
 return report
if __name__=='__main__':
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('source',type=Path);p.add_argument('target',type=Path);p.add_argument('delta',type=Path);a=p.parse_args();print(json.dumps(build(a.source,a.target,a.delta),indent=2))
