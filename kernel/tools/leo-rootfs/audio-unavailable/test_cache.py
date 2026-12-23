from pathlib import Path
import hashlib,struct,sys,unittest
ROOT=Path('/workspace/HD2');sys.path.insert(0,str(ROOT/'private-reference/analysis/ios6-run23-about-20261015/python-deps'))
from capstone import Cs,CS_ARCH_ARM,CS_MODE_ARM
import patch_cache as p
class CacheTests(unittest.TestCase):
 def test_scoped_import_errors_with_unchanged_rest_and_cache_header(self):
  b=(ROOT/'private-reference/ios6-work/dyld_shared_cache_armv7').read_bytes();out=p.patch(b);self.assertEqual(len(out),len(b));allowed=set();md=Cs(CS_ARCH_ARM,CS_MODE_ARM)
  for va in p.STUB_VA:
   off=p.offset(b,va);allowed.update(range(off,off+16));self.assertEqual([(i.mnemonic,i.op_str) for i in md.disasm(out[off:off+16],va)],[('movw','r0, #0xfa24'),('movt','r0, #0xffff'),('bx','lr'),('mov','r0, r0')])
  central=p.offset(b,0x30bd4510);allowed.update(range(central,central+6));self.assertEqual(b[central:central+6].hex(),'f0b503af2de9');self.assertEqual([(i.mnemonic,i.op_str) for i in Cs(CS_ARCH_ARM,16).disasm(out[central:central+6],0x30bd4510)],[('mov.w','r0, #-1'),('bx','lr')])
  self.assertTrue({i for i,(a,c) in enumerate(zip(b,out)) if a!=c}.issubset(allowed));self.assertEqual(out[:0x1000],b[:0x1000]);self.assertEqual(struct.unpack_from('<Q',b,0x30)[0],0)
  with self.assertRaises(ValueError):p.patch(out)
  with self.assertRaises(ValueError):p.patch(b'not the pinned cache')
if __name__=='__main__':unittest.main()
