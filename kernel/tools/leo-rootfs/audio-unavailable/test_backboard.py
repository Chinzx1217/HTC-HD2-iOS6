from pathlib import Path
import hashlib,unittest
import legacy_sign,patch_backboard as p,patch_springboard
from read_hfs_member import locate
ROOT=Path('/workspace/HD2')
class IdentityTests(unittest.TestCase):
 def test_only_exact_new_springboard_pin_and_one_page_hash(self):
  with (ROOT/'private-reference/analysis/claude-run36-mediaserverd/ROOTFS.f46.HFS').open('rb') as f:original,_=locate(f,path='/usr/libexec/backboardd');sb,_=locate(f,path='/System/Library/CoreServices/SpringBoard.app/SpringBoard')
  new_sb=patch_springboard.patch(sb);out=p.patch(original,new_sb);a=legacy_sign.verify_legacy(original);b=legacy_sign.verify_legacy(out);self.assertEqual(out[p.PIN_OFFSET:p.PIN_OFFSET+20],p.NEW_CDHASH);self.assertNotIn(p.OLD_CDHASH,out);self.assertEqual(hashlib.sha1(legacy_sign.verify_legacy(new_sb)['blobs'][0]).digest(),p.NEW_CDHASH)
  self.assertEqual(a['identifier'],b['identifier']);self.assertTrue(all(b['blobs'][k]==v for k,v in a['blobs'].items() if k));start=b['positions'][0]+b['hash_offset']+(p.PIN_OFFSET//4096)*20;allowed=set(range(p.PIN_OFFSET,p.PIN_OFFSET+20))|set(range(start,start+20));self.assertTrue({i for i,(x,y) in enumerate(zip(original,out)) if x!=y}.issubset(allowed))
  for invalid in (sb,b'wrong image',new_sb[:-1]):
   with self.assertRaises(ValueError):p.patch(original,invalid)
  with self.assertRaises(ValueError):p.patch(out,new_sb)
if __name__=='__main__':unittest.main()
