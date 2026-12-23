from pathlib import Path
import hashlib,importlib.util,json,tempfile,unittest
SCRIPT=Path(__file__).with_name('apply_update.py')
class UpdateTests(unittest.TestCase):
 def setup_fixture(self):
  self.assertTrue(SCRIPT.exists(),'installer missing')
  spec=importlib.util.spec_from_file_location('run20_update',SCRIPT);m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
  base=Path(tempfile.mkdtemp(prefix='hd2-run20-update-test-'));bundle=base/'bundle';bundle.mkdir();root=base/'original.HFS';old=bytes(range(256))*4;root.write_bytes(old);new=bytearray(old);new[8:12]=b'HOME';new[32:36]=b'POWR';new[90:110]=b'h'*20
  m.ROOT_SIZE=len(old);m.INPUT_SHA=hashlib.sha256(old).hexdigest();m.OUTPUT_SHA=hashlib.sha256(new).hexdigest();m.PATCHES=[{'offset':8,'old':old[8:12].hex(),'new':b'HOME'.hex()},{'offset':32,'old':old[32:36].hex(),'new':b'POWR'.hex()},{'offset':90,'old':old[90:110].hex(),'new':(b'h'*20).hex()}]
  m.BOOT_HASHES={}
  for name in ('XNU6/zImage','XNU6/startup.txt','IOS7/BOOTLOG8.BIN'):
   p=bundle/name;p.parent.mkdir(parents=True,exist_ok=True);p.write_bytes(name.encode());m.BOOT_HASHES[name]=m.sha(p)
  (bundle/'rootfs-controls-delta.json').write_text(json.dumps({'input_sha256':m.INPUT_SHA,'output_sha256':m.OUTPUT_SHA,'bytes':m.ROOT_SIZE,'patches':m.PATCHES}))
  return m,base,bundle,root,old,bytes(new)
 def test_clone_patch_exact_ranges_and_preserve_source(self):
  m,b,bundle,root,old,new=self.setup_fixture();out=b/'output';m.apply(root,out,bundle);self.assertEqual(root.read_bytes(),old);self.assertEqual((out/'ios6/ROOTFS.HFS').read_bytes(),new)
  for name in m.BOOT_HASHES:self.assertEqual((out/name).read_bytes(),(bundle/name).read_bytes())
  self.assertEqual(m.sha(out/'ios6/ROOTFS.HFS'),m.OUTPUT_SHA)
 def test_existing_output_never_overwritten(self):
  m,b,bundle,root,old,new=self.setup_fixture();out=b/'output';out.mkdir();(out/'keep').write_text('keep')
  with self.assertRaises(ValueError):m.apply(root,out,bundle)
  self.assertEqual((out/'keep').read_text(),'keep');self.assertEqual(root.read_bytes(),old)
 def test_wrong_source_rejected_before_output_creation(self):
  m,b,bundle,root,old,new=self.setup_fixture();root.write_bytes(b'x'*len(old));out=b/'output'
  with self.assertRaises(ValueError):m.apply(root,out,bundle)
  self.assertFalse(out.exists());self.assertEqual(root.read_bytes(),b'x'*len(old))
 def test_modified_boot_payload_rejected_before_copy(self):
  m,b,bundle,root,old,new=self.setup_fixture();(bundle/'XNU6/zImage').write_bytes(b'wrong');out=b/'output'
  with self.assertRaises(ValueError):m.apply(root,out,bundle)
  self.assertFalse(out.exists());self.assertEqual(root.read_bytes(),old)
 def test_modified_patch_manifest_rejected_before_copy(self):
  m,b,bundle,root,old,new=self.setup_fixture();p=bundle/'rootfs-controls-delta.json';d=json.loads(p.read_text());d['patches'][0]['offset']=9;p.write_text(json.dumps(d));out=b/'output'
  with self.assertRaises(ValueError):m.apply(root,out,bundle)
  self.assertFalse(out.exists());self.assertEqual(root.read_bytes(),old)
if __name__=='__main__':unittest.main()
