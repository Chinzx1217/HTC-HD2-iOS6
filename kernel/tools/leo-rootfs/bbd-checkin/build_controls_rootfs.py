#!/usr/bin/env python3
"""Clone pinned run19 HFSX; modify only same-length backboardd fork bytes."""
from pathlib import Path
import argparse,hashlib,json,shutil,struct
from patch_controls import patch_controls,INPUT_SHA256,SITES
from patch import signature
ROOT_SHA='5bd2a7f713a9f1804f31c39aaacfdd20ee3371952ae96d6be7a42bd54540293d'
def sha(path):
 h=hashlib.sha256()
 with Path(path).open('rb') as f:
  while b:=f.read(4<<20):h.update(b)
 return h.hexdigest()
def locate(f,expected_sha=INPUT_SHA256):
 f.seek(1024);header=f.read(512);assert header[:2]==b'HX';block=struct.unpack_from('>I',header,40)[0];assert block==8192
 def translate(ext,pos):
  for a,n in ext:
   if pos<n*block:return a*block+pos
   pos-=n*block
  raise ValueError('fork outside inline extents')
 catalog=[struct.unpack_from('>II',header,288+i*8) for i in range(8)];catalog=[x for x in catalog if x[1]]
 def read(pos,n):
  off=translate(catalog,pos);assert translate(catalog,pos+n-1)==off+n-1;f.seek(off);return f.read(n)
 h=read(0,64);ns=struct.unpack_from('>H',h,32)[0];node=struct.unpack_from('>I',h,24)[0];assert 512<=ns<=32768;records=[];seen=set()
 while node:
  assert node not in seen and len(seen)<100000;seen.add(node);b=read(node*ns,ns);assert b[8]==255;nr=struct.unpack_from('>H',b,10)[0];assert nr<ns//4
  for i in range(nr):
   off=struct.unpack_from('>H',b,ns-2*(i+1))[0];kl=struct.unpack_from('>H',b,off)[0];parent=struct.unpack_from('>I',b,off+2)[0];nl=struct.unpack_from('>H',b,off+6)[0];assert nl<=255 and kl>=6+2*nl
   name=b[off+8:off+8+nl*2].decode('utf-16-be');p=off+((kl+3)&~1);typ=struct.unpack_from('>H',b,p)[0]
   if typ in (1,2):records.append((name,parent,typ,struct.unpack_from('>I',b,p+8)[0],b[p:p+248]))
  node=struct.unpack_from('>I',b,0)[0]
 def one(name,parent,typ):
  rows=[x for x in records if x[:3]==(name,parent,typ)];assert len(rows)==1;return rows[0]
 usr=one('usr',2,1);libexec=one('libexec',usr[3],1);entry=one('backboardd',libexec[3],2)[4];size=struct.unpack_from('>Q',entry,88)[0];assert size==333120
 ext=[struct.unpack_from('>II',entry,104+i*8) for i in range(8)];ext=[x for x in ext if x[1]];contents=bytearray()
 for a,n in ext:f.seek(a*block);contents+=f.read(min(n*block,size-len(contents)))
 assert len(contents)==size and hashlib.sha256(contents).hexdigest()==expected_sha
 return bytes(contents),lambda p:translate(ext,p)
def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('input',type=Path);p.add_argument('output',type=Path);p.add_argument('delta',type=Path);a=p.parse_args()
 if a.output.exists() or a.delta.exists():raise ValueError('output exists; no overwrite')
 if sha(a.input)!=ROOT_SHA:raise ValueError('wrong source ROOTFS')
 with a.input.open('rb') as f:old,physical=locate(f)
 new=patch_controls(old);blobs,ho,_,_=signature(old);regions=[(off,4) for off,_,_ in SITES]+[(blobs[0][0]+ho+3*20,20)]
 patches=[]
 for off,n in regions:
  pos=physical(off);assert physical(off+n-1)==pos+n-1;patches.append({'offset':pos,'old':old[off:off+n].hex(),'new':new[off:off+n].hex()})
 a.output.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(a.input,a.output)
 with a.output.open('r+b') as f:
  for patch in patches:
   f.seek(patch['offset']);assert f.read(len(bytes.fromhex(patch['old'])))==bytes.fromhex(patch['old']);f.seek(patch['offset']);f.write(bytes.fromhex(patch['new']))
 with a.output.open('rb') as f:actual,_=locate(f,hashlib.sha256(new).hexdigest())
 if actual!=new:raise ValueError('readback failed')
 report={'input_sha256':ROOT_SHA,'output_sha256':sha(a.output),'bytes':a.output.stat().st_size,'patches':patches,'backboardd_input_sha256':INPUT_SHA256,'backboardd_output_sha256':hashlib.sha256(new).hexdigest(),'scope':'Only two original-SpringBoard backlight calls; existing audit-bound identity and slot5 check unchanged; common entitlement helper untouched','signature':'ad hoc SHA1 v0x20100; no Apple CMS signature fabricated'}
 with a.delta.open('x') as f:json.dump(report,f,indent=2);f.write('\n')
 print(json.dumps(report,indent=2))
if __name__=='__main__':main()
