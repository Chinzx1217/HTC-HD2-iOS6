from pathlib import Path
import hashlib,subprocess,tempfile,unittest
from patch_controls import patch_controls,INPUT_SHA256
from patch import signature,verify_signature,thumb_bl
ROOT=Path(__file__).resolve().parents[4]
class BacklightPatchTests(unittest.TestCase):
 def test_only_two_backlight_calls_and_one_adhoc_page_hash(self):
  original=(ROOT/'private-reference/analysis/qemu-hd2-ls-20261013/backboardd-workspace-final').read_bytes();self.assertEqual(hashlib.sha256(original).hexdigest(),INPUT_SHA256)
  out=patch_controls(original);self.assertEqual(len(out),len(original));verify_signature(out)
  before,ho,nc,limit=signature(original);after=signature(out)[0]
  allowed=set(range(0x3d1a,0x3d1e))|set(range(0x3d9e,0x3da2))|set(range(before[0][0]+ho+3*20,before[0][0]+ho+4*20))
  self.assertTrue(all(i in allowed for i,(a,b) in enumerate(zip(original,out)) if a!=b))
  for slot in (2,5,0x10000):self.assertEqual(before[slot][1],after[slot][1])
  self.assertEqual(out[0x1e570:0x1e646],original[0x1e570:0x1e646]);self.assertEqual(out[0x115c:0x1314],original[0x115c:0x1314]);self.assertEqual(out[0x3d1a:0x3d1e],thumb_bl(0x4d1a,0x215c));self.assertEqual(out[0x3d9e:0x3da2],thumb_bl(0x4d9e,0x215c))
  with self.assertRaises(ValueError):patch_controls(out)
  with self.assertRaises(ValueError):patch_controls(bytes(len(original)))
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp)/'backboardd';p.write_bytes(out);r=subprocess.run(['codesign','--verify','--strict',str(p)],capture_output=True,text=True);self.assertEqual(r.returncode,0,r.stderr)
if __name__=='__main__':unittest.main()
