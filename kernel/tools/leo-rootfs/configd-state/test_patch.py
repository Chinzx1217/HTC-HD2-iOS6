"""Version-bound configd state publication: scope, ABI target and legacy hashes."""
from pathlib import Path
import hashlib,importlib.util,subprocess,tempfile,unittest
HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[3]
class ConfigdPatchTests(unittest.TestCase):
 def test_native_publication_call_and_legacy_signature_only(self):
  self.assertTrue((HERE/'patch_configd.py').exists(),'missing measured InterfaceNamer publication fix')
  spec=importlib.util.spec_from_file_location('configd_patch',HERE/'patch_configd.py');m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
  original=(ROOT/'private-reference/analysis/ios6-run21-configd-20261014/configd').read_bytes()
  self.assertEqual(hashlib.sha256(original).hexdigest(),m.INPUT_SHA256)
  out=m.patch_configd(original);self.assertEqual(len(out),len(original));m.verify_signature(out)
  before,ho,nc,limit=m.signature(original);after=m.signature(out)[0]
  page=m.HOOK_OFFSET//4096;hashpos=before[0][0]+ho+page*20
  allowed=set(range(m.HOOK_OFFSET,m.HOOK_OFFSET+4))|set(range(hashpos,hashpos+20))
  changed={i for i,(a,b) in enumerate(zip(original,out)) if a!=b};self.assertTrue(changed);self.assertTrue(changed<=allowed)
  self.assertEqual(out[m.HOOK_OFFSET:m.HOOK_OFFSET+4],m.thumb_bl(m.HOOK_VM,m.UPDATE_STORE_VM))
  for slot in (2,5,65536):self.assertEqual(before[slot][1],after[slot][1])
  self.assertEqual(before[65536][1].hex(),'fade0b0100000008')
  self.assertEqual(before[0][1][:ho],after[0][1][:ho])
  with self.assertRaises(ValueError):m.patch_configd(out)
  bad=bytearray(original);bad[100]^=1
  with self.assertRaises(ValueError):m.patch_configd(bytes(bad))
  bad=bytearray(out);bad[m.HOOK_OFFSET]^=1
  with self.assertRaises(ValueError):m.verify_signature(bytes(bad))
  with tempfile.TemporaryDirectory() as t:
   p=Path(t)/'configd';p.write_bytes(out);r=subprocess.run(['codesign','--verify','--strict',str(p)],capture_output=True,text=True);self.assertEqual(r.returncode,0,r.stderr)
if __name__=='__main__':unittest.main()
