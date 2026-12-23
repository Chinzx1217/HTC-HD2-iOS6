from pathlib import Path
import importlib.util,unittest
HERE=Path(__file__).resolve().parent
class CacheManifestTests(unittest.TestCase):
 def test_real_pinned_unsigned_cache_and_dyld_manifest(self):
  self.assertTrue((HERE/'generate_cache_manifest.py').exists(),'missing pinned local cache manifest generator')
  spec=importlib.util.spec_from_file_location('cache_manifest',HERE/'generate_cache_manifest.py');m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
  root=HERE.parents[3]/'analysis/ios6-run41-runtime-integrity-20261017'
  cache=(root/'dyld_shared_cache_armv7').read_bytes();dyld=(root/'dyld').read_bytes()
  out=m.manifest(cache,dyld);self.assertEqual(out['exec_bytes'],153972736);self.assertEqual(out['page_count'],37591)
  self.assertEqual(len(out['hashes']),37591);self.assertEqual(len(out['dyld_cdhash']),40)
  for name,data,other in [('cache',cache,dyld),('dyld',dyld,cache)]:
   changed=bytearray(data);changed[len(changed)//2]^=1
   with self.assertRaises(ValueError):m.manifest(bytes(changed),other) if name=='cache' else m.manifest(other,bytes(changed))
  with self.assertRaises(ValueError):m.manifest(cache[:-1],dyld)

 def test_reviewed_htc_phone_cache_has_distinct_whole_identity_and_exact_changed_pages(self):
  spec=importlib.util.spec_from_file_location('cache_manifest',HERE/'generate_cache_manifest.py');m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
  root=HERE.parents[3]/'analysis/ios6-run41-runtime-integrity-20261017';original=(root/'dyld_shared_cache_armv7').read_bytes();ported=(root/'cache-htc-phone/dyld_shared_cache_armv7').read_bytes();dyld=(root/'dyld').read_bytes()
  a=m.manifest(original,dyld);b=m.manifest(ported,dyld)
  self.assertEqual(b['cache_sha256'],'99cba4a9b24480cab864a8c3a598f26c48097ce993065138a4fa95122eff9f0d');self.assertNotEqual(a['cache_sha256'],b['cache_sha256'])
  self.assertEqual([i for i,(x,y)in enumerate(zip(a['hashes'],b['hashes']))if x!=y],[0x8630,0x8631])
  self.assertEqual(a['dyld_cdhash'],b['dyld_cdhash']);self.assertEqual(a['page_count'],b['page_count'])
  changed=bytearray(ported);changed[0x8630800]^=1
  with self.assertRaises(ValueError):m.manifest(bytes(changed),dyld)

 def test_reviewed_owned_wifi_job_cache_preserves_every_other_page_identity(self):
  spec=importlib.util.spec_from_file_location('cache_manifest',HERE/'generate_cache_manifest.py');m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
  root=HERE.parents[3]/'analysis';baseline=(root/'ios6-run41-runtime-integrity-20261017/cache-htc-phone/dyld_shared_cache_armv7').read_bytes()
  candidate=(root/'ios6-run43-wifi-dhcp-20261019/cache-bootstrap-candidate-2/dyld_shared_cache_armv7').read_bytes();dyld=(root/'ios6-run41-runtime-integrity-20261017/dyld').read_bytes()
  a=m.manifest(baseline,dyld);b=m.manifest(candidate,dyld)
  self.assertEqual(b['cache_sha256'],'d2e9fae6b4d1db4f0df31a55f31aa1c550a502ea70792b2496b255429bc4a8ae')
  self.assertEqual([i for i,(x,y)in enumerate(zip(a['hashes'],b['hashes']))if x!=y],list(range(19,40)))
  self.assertEqual(a['dyld_cdhash'],b['dyld_cdhash']);self.assertEqual(a['page_count'],b['page_count']);self.assertFalse(b['cache_signed'])
  for offset in [0x13ea8,0x8630800,len(candidate)-1]:
   changed=bytearray(candidate);changed[offset]^=1
   with self.assertRaises(ValueError):m.manifest(bytes(changed),dyld)
  with self.assertRaises(ValueError):m.manifest(candidate[:-1],dyld)

if __name__=='__main__':unittest.main()
