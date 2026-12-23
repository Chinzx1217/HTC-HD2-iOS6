from pathlib import Path
import subprocess,tempfile,unittest,hashlib,sys
from patch_workspace import patch_workspace,PAYLOAD_SHA256
from patch import signature,verify_signature
HERE=Path(__file__).resolve().parent;ROOT=HERE.parents[3]
class WorkspacePatchTests(unittest.TestCase):
 def test_only_two_call_sites_padding_and_three_hashes(self):
  original=(ROOT/'private-reference/ios6-work/run15-originals/backboardd').read_bytes()
  payload=(ROOT/'private-reference/analysis/qemu-hd2-ls-20261013/workspace-gate-final.bin').read_bytes()
  self.assertEqual(hashlib.sha256(payload).hexdigest(),PAYLOAD_SHA256)
  out=patch_workspace(original,payload);self.assertEqual(len(out),len(original));verify_signature(out)
  before,ho,nc,limit=signature(original);after=signature(out)[0]
  allowed=set(range(0x115c,0x115c+440))|set(range(0x2608c,0x26090))|set(range(0x1016e,0x10172))
  for page in (1,16,38):allowed.update(range(before[0][0]+ho+page*20,before[0][0]+ho+(page+1)*20))
  self.assertTrue(all(i in allowed for i,(a,b) in enumerate(zip(original,out)) if a!=b))
  for slot in (2,5,0x10000):self.assertEqual(before[slot][1],after[slot][1])
  with tempfile.TemporaryDirectory() as t:
   p=Path(t)/'backboardd';p.write_bytes(out)
   r=subprocess.run(['codesign','--verify','--strict',str(p)],capture_output=True,text=True);self.assertEqual(r.returncode,0,r.stderr)
  for blob in (b'',payload[:-1],bytes(440)):
   with self.assertRaises(ValueError):patch_workspace(original,blob)
  changed=bytearray(original);changed[0x1016e]^=1
  with self.assertRaises(ValueError):patch_workspace(bytes(changed),payload)
if __name__=='__main__':unittest.main()
