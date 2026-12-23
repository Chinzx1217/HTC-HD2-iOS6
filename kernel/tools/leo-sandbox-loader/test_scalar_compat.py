from pathlib import Path
import importlib.util,struct,unittest
HERE=Path(__file__).resolve().parent
class ScalarCompatTests(unittest.TestCase):
 def implementation(self):
  p=HERE/'scalar_compat.py';self.assertTrue(p.exists(),'missing bounded ARM scalar compatibility transform');s=importlib.util.spec_from_file_location('sc',p);m=importlib.util.module_from_spec(s);s.loader.exec_module(m);return m
 def fixture(self,m):
  d=bytearray(45056);d[0x6468:0x6484]=bytes.fromhex(m.ORIGINAL_WINDOW);return bytes(d)
 def test_exact_sites_and_register_preserving_stores(self):
  m=self.implementation();d=self.fixture(m);out,patches=m.transform(d)
  self.assertEqual(len(out),len(d));self.assertEqual(out[0x6468:0x646c],bytes.fromhex('aff30080'))
  self.assertEqual(out[0x1000:0x1008],bytes.fromhex('22606260a260e260'))
  self.assertEqual(m.branch_target(out[0x6480:0x6484],0x6480),0x1000)
  self.assertEqual(m.branch_target(out[0x1008:0x100c],0x1008),0x6484)
  allowed=set(range(0x6468,0x646c))|set(range(0x6480,0x6484))|set(range(0x1000,0x100c))
  self.assertTrue(all(a==b for i,(a,b) in enumerate(zip(d,out)) if i not in allowed))
  self.assertEqual(len(patches),5);self.assertEqual(d,self.fixture(m))
  # Execute only the four actual Thumb STR encodings against bounded memory.
  for initial in (0,0x55,0xff):
   memory=bytearray([initial]*32);regs=list(range(16));regs[2]=0;regs[4]=8;before=regs[:];flags=0xf8000033
   for off in range(0,8,2):
    op=struct.unpack_from('<H',out,0x1000+off)[0];self.assertEqual(op&0xf800,0x6000);imm=((op>>6)&31)*4;rn=(op>>3)&7;rt=op&7;struct.pack_into('<I',memory,regs[rn]+imm,regs[rt])
   self.assertEqual(memory[:8],bytes([initial]*8));self.assertEqual(memory[8:24],bytes(16));self.assertEqual(memory[24:],bytes([initial]*8));self.assertEqual(regs,before);self.assertEqual(flags,0xf8000033)
 def test_every_precondition_and_padding_mutation_rejects(self):
  m=self.implementation();d=self.fixture(m)
  for i in list(range(0x6468,0x6484))+list(range(0x1000,0x100c)):
   changed=bytearray(d);changed[i]^=1
   with self.subTest(offset=i),self.assertRaises(ValueError):m.transform(bytes(changed))
  for changed in (d[:-1],d+bytes(1),bytearray(d)):
   with self.assertRaises(ValueError):m.transform(changed)
 def test_thumb_wide_branch_bounds_and_signed_offsets(self):
  m=self.implementation()
  for a,b in ((0x1000,0x6484),(0x6480,0x1000),(0x100000,0),(0,0xfffffe),(0xfffffc,0)):
   instruction=m.branch(a,b);self.assertEqual(m.branch_target(instruction,a),b)
  for a,b in ((1,4),(0,3),(0,0x1000004),(0x1000002,0)):
   with self.assertRaises(ValueError):m.branch(a,b)
if __name__=='__main__':unittest.main()
