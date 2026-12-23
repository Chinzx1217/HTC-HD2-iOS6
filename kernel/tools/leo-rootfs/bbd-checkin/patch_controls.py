#!/usr/bin/env python3
"""Two measured SpringBoard backlight RPCs reuse the existing identity gate.
The common entitlement helper and all other backboardd RPCs stay untouched.
"""
import argparse,hashlib,json
from pathlib import Path
from patch import signature,verify_signature,thumb_bl
INPUT_SHA256='4968da3dea219d3480727ebcd440456233e8d7ef3b120cf5499e45ee86444816'
SITES=((0x3d1a,0x4d1a,bytes.fromhex('1af029fc')),(0x3d9e,0x4d9e,bytes.fromhex('1af0e7fb')))
def patch_controls(current):
 if hashlib.sha256(current).hexdigest()!=INPUT_SHA256:raise ValueError('wrong version; preserve and use the known run19 binary')
 verify_signature(current);out=bytearray(current)
 for off,vm,want in SITES:
  if current[off:off+4]!=want:raise ValueError('unexpected backlight entitlement call')
  out[off:off+4]=thumb_bl(vm,0x215c)
 before,ho,nc,limit=signature(current);pos=before[0][0]
 out[pos+ho+3*20:pos+ho+4*20]=hashlib.sha1(out[3*4096:4*4096]).digest()
 verify_signature(out)
 after=signature(out)[0]
 for slot in (2,5,0x10000):
  if before[slot][1]!=after[slot][1]:raise ValueError('protected signature slot changed')
 return bytes(out)
def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('input',type=Path);p.add_argument('output',type=Path);a=p.parse_args();b=patch_controls(a.input.read_bytes())
 with a.output.open('xb') as f:f.write(b)
 a.output.chmod(0o755);print(json.dumps({'sha256':hashlib.sha256(b).hexdigest(),'length':len(b),'sites':['SetBacklightFactorPending:6000000','SetBacklightFactorWithFadeDuration:6000001'],'identity_gate_unchanged':True,'signature':'existing ad hoc v0x20100 SHA1; requirements/entitlements/emptyCMS unchanged'},indent=2))
if __name__=='__main__':main()
