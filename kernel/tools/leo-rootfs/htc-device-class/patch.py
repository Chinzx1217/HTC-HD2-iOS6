"""Exact local MobileGestalt compatibility for the actual HTC Leo board.

Classify this one model as the existing phone UI family. Keep hw.machine,
ProductType, About model, identifiers and every security decision unchanged.
The carrier is the already unsigned local RUN38 cache; no Apple CMS claim.
"""
import hashlib,struct
INPUT_SHA='cc36596bcf20337bb88058ea6b55edd599108e40a72f2144ccc0c599ec8dd4b8'
CACHE_BYTES=240625750
SITE=0x38631680
CAVE=0x38630800
PHONE=0x386316b0
OLD=bytes.fromhex('44f67440')
def branch(source,target):
 delta=target-source-4
 if source&1 or target&1 or not -(1<<24)<=delta<(1<<24):raise ValueError('Thumb branch range/alignment')
 v=delta&0x1ffffff;s=(v>>24)&1;i1=(v>>23)&1;i2=(v>>22)&1
 return struct.pack('<HH',0xf000|(s<<10)|((v>>12)&1023),0x9000|((1^i1^s)<<13)|((1^i2^s)<<11)|((v>>1)&2047))
def shim():
 # CBZ null to replay; eight bounded byte comparisons include the terminator.
 replay=CAVE+54;delta=replay-CAVE-4
 code=bytearray(struct.pack('<H',0xb100|(((delta>>6)&1)<<9)|(((delta>>1)&31)<<3)|4))
 for i,value in enumerate(b'HTC Leo\0'):
  pc=CAVE+len(code)+4;distance=(replay-pc-4)//2
  if not -128<=distance<=127:raise ValueError('conditional branch range')
  code+=struct.pack('<HHH',0x7800|(i<<6)|(4<<3),0x2800|value,0xd100|(distance&255))
 code+=branch(CAVE+len(code),PHONE)
 assert len(code)==54
 code+=OLD+branch(replay+4,SITE+4)
 assert len(code)==62
 return bytes(code)
def transform(cache):
 if type(cache)is not bytes or len(cache)!=CACHE_BYTES or hashlib.sha256(cache).hexdigest()!=INPUT_SHA:
  raise ValueError('not exact reviewed unsigned RUN38 cache')
 site=SITE-0x30000000;cave=CAVE-0x30000000;header=0x8630000
 if cache[site:site+4]!=OLD or cache[cave:cave+62]!=bytes(62):raise ValueError('original code/padding changed')
 if cache[header:header+4]!=bytes.fromhex('cefaedfe') or struct.unpack_from('<I',cache,header+20)[0]+28>0x800:
  raise ValueError('original MobileGestalt layout changed')
 out=bytearray(cache);out[site:site+4]=branch(SITE,CAVE);out[cave:cave+62]=shim();return bytes(out)
