"""Exact scalar port of one donor NEON zero-initialization; no policy change.

Caller must first authenticate the complete donor and module layout. The
window proves r2=0 and untouched until VSTM; r4 already points at sp+0x5c.
Only STR (without flags or writeback) and unconditional branches are added.
No GPR, LR, SP or CPSR changes; d16/d17 have no other use in either module.
"""
import struct
NAME='armv7-no-kernel-neon-v1'
ORIGINAL_WINDOW='c0ef500008680022cb497e440d9313f0010f006879441c90c4ec040b'
def require(ok,message):
 if not ok:raise ValueError(message)
def branch(source,target):
 require(type(source)is int and type(target)is int and source>=0 and target>=0 and not(source&1 or target&1),'branch alignment/type')
 delta=target-source-4;require(-(1<<24)<=delta<(1<<24),'wide branch range')
 value=delta&0x1ffffff;s=(value>>24)&1;i1=(value>>23)&1;i2=(value>>22)&1
 first=0xf000|(s<<10)|((value>>12)&0x3ff)
 second=0x9000|((1^i1^s)<<13)|((1^i2^s)<<11)|((value>>1)&0x7ff)
 return struct.pack('<HH',first,second)
def branch_target(instruction,source):
 first,second=struct.unpack('<HH',instruction);require(first&0xf800==0xf000 and second&0xd000==0x9000,'not a wide unconditional branch')
 s=(first>>10)&1;i1=1^((second>>13)&1)^s;i2=1^((second>>11)&1)^s
 value=(s<<24)|(i1<<23)|(i2<<22)|((first&0x3ff)<<12)|((second&0x7ff)<<1)
 if s:value-=1<<25
 return source+4+value
def transform(image):
 require(type(image)is bytes and len(image)==45056,'exact Sandbox image size/type')
 require(image[0x6468:0x6484]==bytes.fromhex(ORIGINAL_WINDOW),'original zero-initialization window changed')
 require(image[0x1000:0x100c]==bytes(12),'scalar shim padding is occupied')
 replacements=((0x6468,bytes.fromhex('aff30080')),(0x6480,branch(0x6480,0x1000)),(0x1000,bytes.fromhex('22606260a260e260')+branch(0x1008,0x6484)))
 out=bytearray(image);patches=[]
 for offset,data in replacements:
  for pos in range(0,len(data),4):patches.append((offset+pos,struct.unpack_from('<I',image,offset+pos)[0],struct.unpack_from('<I',data,pos)[0]))
  out[offset:offset+len(data)]=data
 return bytes(out),tuple(patches)
