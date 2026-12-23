from pathlib import Path
import hashlib,struct,sys,unittest
ROOT=Path('/workspace/HD2');sys.path.insert(0,str(ROOT/'private-reference/analysis/ios6-run23-about-20261015/python-deps'))
from capstone import Cs,CS_ARCH_ARM,CS_MODE_ARM
import legacy_sign
import patch_springboard as p
B=(ROOT/'private-reference/analysis/ios6-run37-audio-20261016/SpringBoard.run36').read_bytes()
class PatchTests(unittest.TestCase):
 def test_scoped_arm_stubs_return_native_error_and_preserve_signature(self):
  before=bytes(B);out=p.patch(B);self.assertEqual(B,before);self.assertEqual(len(out),len(B));info=legacy_sign.verify_legacy(out);old=legacy_sign.verify_legacy(B)
  self.assertEqual(info['identifier'],old['identifier']);self.assertEqual(info['blobs'][2],old['blobs'][2]);self.assertEqual(info['blobs'][5],old['blobs'][5]);self.assertEqual(info['cms'],old['cms'])
  allowed=set(range(p.SHIM_OFFSET,p.SHIM_OFFSET+12))
  md=Cs(CS_ARCH_ARM,CS_MODE_ARM)
  for name,offset in p.STUBS.items():
   self.assertEqual(B[offset:offset+4],bytes.fromhex('f4fc9fe5'));allowed.update(range(offset,offset+4));i=list(md.disasm(out[offset:offset+4],offset+0x1000));self.assertEqual([(j.mnemonic,j.op_str) for j in i],[('b','#'+hex(p.SHIM_OFFSET+0x1000))])
  cs=info['positions'][0]+info['hash_offset']
  for page in (p.SHIM_OFFSET//4096,next(iter(p.STUBS.values()))//4096):allowed.update(range(cs+page*20,cs+(page+1)*20))
  self.assertTrue({i for i,(a,b) in enumerate(zip(B,out)) if a!=b}.issubset(allowed))
  instructions=[(i.mnemonic,i.op_str) for i in md.disasm(out[p.SHIM_OFFSET:p.SHIM_OFFSET+12],p.SHIM_OFFSET+0x1000)]
  self.assertEqual(instructions,[('movw','r0, #0xfa24'),('movt','r0, #0xffff'),('bx','lr')]);self.assertEqual(struct.unpack('<i',struct.pack('<I',0xfffffa24))[0],-1500)
 def test_wrong_input_rejected_without_mutation(self):
  bad=bytearray(B);bad[0x12345]^=1
  with self.assertRaises(ValueError):p.patch(bytes(bad))
  with self.assertRaises(ValueError):p.patch(p.patch(B))
if __name__=='__main__':unittest.main()
