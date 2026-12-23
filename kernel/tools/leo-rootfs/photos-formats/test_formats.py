from pathlib import Path
import hashlib,importlib.util,os,plistlib,unittest
HERE=Path(__file__).parent
class FormatsTests(unittest.TestCase):
 def implementation(self):
  p=HERE/'formats.py';self.assertTrue(p.exists(),'missing bounded original formats restore');spec=importlib.util.spec_from_file_location('formats',p);m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m);return m
 def test_unapproved_or_malformed_source_never_generates_a_resource(self):
  m=self.implementation()
  for data in (b'',b'not a plist',plistlib.dumps({'ImageSpecifications':[]})):
   with self.assertRaises(ValueError):m.prepare(data)
 @unittest.skipUnless(os.environ.get('LEO_CHECKPOINT_SOURCE'),'set exact preserved CoreServices Checkpoint.xml')
 def test_actual_source_retains_only_exact_original_image_specifications(self):
  m=self.implementation();data=Path(os.environ['LEO_CHECKPOINT_SOURCE']).read_bytes();original=plistlib.loads(data);output=m.prepare(data);v=plistlib.loads(output)
  self.assertEqual(set(v),{'ImageSpecifications'});self.assertEqual(v['ImageSpecifications'],original['ImageSpecifications'])
  self.assertEqual(len(v['ImageSpecifications']),24);self.assertTrue(all(type(v['ImageSpecifications'][i])is str and type(v['ImageSpecifications'][i+1])is dict for i in range(0,24,2)))
  self.assertEqual(m.prepare(data),output)
  for i in (0,100,len(data)//2,len(data)-1):
   changed=bytearray(data);changed[i]^=1
   with self.subTest(offset=i),self.assertRaises(ValueError):m.prepare(bytes(changed))
