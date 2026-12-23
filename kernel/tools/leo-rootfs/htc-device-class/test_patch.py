from pathlib import Path
import os,unittest,hashlib,importlib.util,struct
HERE=Path(__file__).parent
class DeviceClassTests(unittest.TestCase):
 def implementation(self):
  p=HERE/'patch.py';self.assertTrue(p.exists(),'missing exact HTC Leo device-class adapter');s=importlib.util.spec_from_file_location('patch',p);m=importlib.util.module_from_spec(s);s.loader.exec_module(m);return m
 def test_exact_thumb_match_routes_only_htc_leo_without_calling_or_changing_identity(self):
  m=self.implementation();code=m.shim();base=m.CAVE;replay=base+54
  for value,want in ((None,m.SITE+4),(b'HTC Leo\0',m.PHONE),(b'HTC LeoX\0',m.SITE+4),(b'HTC HD2\0',m.SITE+4),(b'iPad2,1\0',m.SITE+4),(b'\0',m.SITE+4),(b'H\0',m.SITE+4),(b'HTC\0',m.SITE+4)):
   regs=[0x11111111+i for i in range(16)];regs[4]=0 if value is None else 0x1000;before=regs[:];pc=base;zero=False;loads=[]
   for count in range(80):
    offset=pc-base
    if not 0<=offset<len(code):break
    op=struct.unpack_from('<H',code,offset)[0]
    if op&0xf500==0xb100:
     self.assertEqual(op&7,4);pc=pc+4+(((op>>9)&1)<<6)+(((op>>3)&31)<<1)if regs[4]==0 else pc+2
    elif op&0xf800==0x7800:
     address=regs[(op>>3)&7]+((op>>6)&31);self.assertIsNotNone(value);self.assertLess(address-0x1000,len(value));loads.append(address-0x1000);regs[op&7]=value[address-0x1000];pc+=2
    elif op&0xf800==0x2800:zero=regs[(op>>8)&7]==(op&255);pc+=2
    elif op&0xff00==0xd100:
     delta=op&255;delta=delta-256 if delta&128 else delta;pc=pc+4+2*delta if not zero else pc+2
    elif pc==replay:self.assertEqual(code[offset:offset+4],bytes.fromhex('44f67440'));regs[0]=0x4c74;pc+=4
    else:
     first,second=struct.unpack_from('<HH',code,offset);self.assertEqual(first&0xf800,0xf000);self.assertEqual(second&0xd000,0x9000)
     s=(first>>10)&1;imm=(s<<24)|((1^((second>>13)&1)^s)<<23)|((1^((second>>11)&1)^s)<<22)|((first&1023)<<12)|((second&2047)<<1);imm=imm-(1<<25)if s else imm;pc=pc+4+imm
   self.assertEqual(pc,want);self.assertEqual(regs[1:15],before[1:15]);self.assertLessEqual(len(loads),8)
 @unittest.skipUnless(os.environ.get('LEO_DEVICECLASS_CACHE'),'set exact RUN38 cache')
 def test_exact_full_cache_and_declared_bytes_only(self):
  m=self.implementation();source=Path(os.environ['LEO_DEVICECLASS_CACHE']).read_bytes();out=m.transform(source);allowed=set(range(m.SITE-0x30000000,m.SITE-0x30000000+4))|set(range(m.CAVE-0x30000000,m.CAVE-0x30000000+len(m.shim())))
  self.assertEqual(len(out),len(source));self.assertEqual({i for i,(a,b)in enumerate(zip(source,out))if a!=b}-allowed,set());self.assertNotEqual(out,source)
  for position in (0,len(source)//2,m.SITE-0x30000000,m.CAVE-0x30000000,len(source)-1):
   changed=bytearray(source);changed[position]^=1
   with self.subTest(position=position),self.assertRaises(ValueError):m.transform(bytes(changed))
  with self.assertRaises(ValueError):m.transform(source[:-1])
