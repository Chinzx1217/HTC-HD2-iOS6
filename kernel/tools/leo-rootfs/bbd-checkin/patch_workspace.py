#!/usr/bin/env python3
"""Two original-SpringBoard check-in call sites; legacy ad hoc hashes only."""
from pathlib import Path
import argparse,hashlib,json,struct
from patch import patch,signature,verify_signature,thumb_bl
PAYLOAD_SHA256='62c45e2cceb48ca68bf96dddc414c22b5e2f7038ceb35d9bf336cbdb026fa4e3'
WORKSPACE_ENTRY=0x226c

def patch_workspace(original,payload):
 if hashlib.sha256(payload).hexdigest()!=PAYLOAD_SHA256 or len(payload)!=440:raise ValueError('unverified workspace payload')
 if original[0x1016e:0x10172]!=bytes.fromhex('2af09eed'):raise ValueError('wrong workspace check-in call')
 out=bytearray(patch(original,payload))
 out[0x1016e:0x10172]=thumb_bl(0x1116e,WORKSPACE_ENTRY)
 blobs,ho,nc,limit=signature(out);cp=blobs[0][0]
 for i in range(nc):out[cp+ho+i*20:cp+ho+(i+1)*20]=hashlib.sha1(out[i*4096:min((i+1)*4096,limit)]).digest()
 verify_signature(out)
 for slot in (2,5,0x10000):
  if signature(original)[0][slot][1]!=signature(out)[0][slot][1]:raise ValueError('changed original signature slot')
 return bytes(out)
def main():
 ap=argparse.ArgumentParser(description=__doc__)
 for n in ('original','payload','output'):ap.add_argument(n,type=Path)
 a=ap.parse_args();r=patch_workspace(a.original.read_bytes(),a.payload.read_bytes())
 with a.output.open('xb') as f:f.write(r)
 a.output.chmod(0o755)
 print(json.dumps({'sha256':hashlib.sha256(r).hexdigest(),'payload_sha256':PAYLOAD_SHA256,'length':len(r),'payload_bytes':440,'checkin_call':'0x2608c','workspace_connection_call':'0x1016e','workspace_entry':'0x226c','scope':'Only two initial check-ins of the original audit-bound SpringBoard','signature':'legacy ad hoc, original requirements/entitlements/empty CMS unchanged'},indent=2))
if __name__=='__main__':main()
