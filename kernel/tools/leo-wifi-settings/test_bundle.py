from pathlib import Path
import unittest,tempfile
try:
 from build import build
except ImportError:
 build=None
class NativeBundleTests(unittest.TestCase):
 def test_real_arm_bundle_is_legacy_signed_and_has_valid_callbacks(self):
  self.assertIsNotNone(build,'Owned Preferences bundle builder not implemented')
  with tempfile.TemporaryDirectory(prefix='hd2-wifi-pane-')as td:
   r=build(Path(td)/'bundle')
   self.assertTrue(r['legacy_sha1_adhoc_zero_entitlements'])
   self.assertGreaterEqual(r['validated_arm_objc_callbacks'],7)
   self.assertTrue(r['imports_verified_in_original_cache'])
   self.assertTrue(r['codesign_verify_strict'])
if __name__=='__main__':unittest.main()
