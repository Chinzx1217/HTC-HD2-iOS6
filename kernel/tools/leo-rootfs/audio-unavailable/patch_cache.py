"""HD2 no-audio profile: native connection failure plus scoped completion imports; no permissions change."""
import hashlib,struct
INPUT_SHA='ec8de93c20b9a3233070a78d7ce9e51b57c43467a94a6bbf03b569446f4d6476'
STUB_VA=(0x362c53a0,0x362c53c0)
def patch(original):
 if hashlib.sha256(original).hexdigest()!=INPUT_SHA:raise ValueError('not pinned original cache')
 if struct.unpack_from('<Q',original,0x30)[0]!=0:raise ValueError('signed shared cache unsupported; no forged signature')
 out=bytearray(original)
 for va,target in zip(STUB_VA,(0x30bd7129,0x30bd74d9)):
  p=offset(original,va)
  if original[p:p+12]!=bytes.fromhex('04c09fe50cc08fe000f09ce5'):raise ValueError('not original ARM PIC stub')
  got=(va+12+struct.unpack_from('<I',original,p+12)[0])&0xffffffff
  if struct.unpack_from('<I',original,offset(original,got))[0]!=target:raise ValueError('wrong native target')
  out[p:p+16]=bytes.fromhex('240a0fe3ff0f4fe31eff2fe10000a0e1')
 # Known HD2 no-audio profile: native connection failure, not a fake server.
 # All 11 direct callers test nonzero and retain their existing error cleanup.
 # Leave initialization/list/guard helper 0x30bd4fcc untouched.
 central=offset(original,0x30bd4510)
 if original[central:central+6]!=bytes.fromhex('f0b503af2de9'):raise ValueError('unexpected audio connect entry')
 out[central:central+6]=bytes.fromhex('4ff0ff307047')
 return bytes(out)

def offset(data,address):
 mo,n=struct.unpack_from('<II',data,16)
 if n>16 or mo+n*32>len(data):raise ValueError('cache map bounds')
 for i in range(n):
  va,size,fo=struct.unpack_from('<QQQ',data,mo+i*32)
  if va<=address and address+16<=va+size and fo+address-va+16<=len(data):return fo+address-va
 raise ValueError('stub not in cache maps')
