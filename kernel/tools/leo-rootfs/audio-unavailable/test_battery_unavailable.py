import hashlib, os, struct, unittest
from pathlib import Path
import battery_unavailable as b
import legacy_sign
class BatteryGuard(unittest.TestCase):
 @unittest.skipUnless(os.environ.get('LEO_BATTERY_SB_INPUT'),'set exact pre-guard RUN42 donor')
 def test_exact_local_guard_with_no_new_entitlements_or_signature_claim(self):
  old=Path(os.environ['LEO_BATTERY_SB_INPUT']).read_bytes();new=b.patch(old)
  a=legacy_sign.verify_legacy(old);z=legacy_sign.verify_legacy(new)
  self.assertEqual(len(old),len(new));self.assertEqual(hashlib.sha256(new).hexdigest(),b.OUTPUT_SHA)
  self.assertEqual({k:v for k,v in a['blobs'].items() if k},{k:v for k,v in z['blobs'].items() if k})
  self.assertEqual(old[0x26e8:0x26f4],new[0x26e8:0x26f4])
  # Exactly three code pages plus their SHA1 CodeDirectory entries change.
  cd=z['blobs'][0];limit=struct.unpack_from('>I',cd,32)[0]
  self.assertEqual(sorted({i//4096 for i in range(limit) if old[i]!=new[i]}),[2,23,225])
  for i in (0,100,0x2700,0x179b0,0xe1da4,len(old)-1):
   bad=bytearray(old);bad[i]^=1
   with self.assertRaises(ValueError):b.patch(bytes(bad))
  with self.assertRaises(ValueError):b.patch(new)
if __name__=='__main__':unittest.main()
