"""RUN37: local SpringBoard system-sound imports return unavailable, no fake completion."""
import hashlib,struct
import legacy_sign
INPUT_SHA='9ef37904533a8ee7e986418c192ad6bcfef1659f9ffaefc9173da805666a7b44'
SHIM_OFFSET=0x26e8
STUBS=dict(zip(('AddSystemSoundCompletion','CreateSystemSoundIDWithPath','PlayAlertSound','PlaySystemSound','PlaySystemSoundWithVibration','RemoveSystemSoundCompletion','StopSystemSound'),range(0x212c78,0x212c94,4)))
def patch(original):
 if hashlib.sha256(original).hexdigest()!=INPUT_SHA:raise ValueError('not pinned original SpringBoard')
 before=legacy_sign.verify_legacy(original)
 if any(original[SHIM_OFFSET:SHIM_OFFSET+12]):raise ValueError('nonzero helper padding')
 out=bytearray(original)
 # ARM movw r0,#0xfa24; movt r0,#0xffff; bx lr -> real OSStatus -1500.
 out[SHIM_OFFSET:SHIM_OFFSET+12]=bytes.fromhex('240a0fe3ff0f4fe31eff2fe1')
 for name,offset in STUBS.items():
  if original[offset:offset+4]!=bytes.fromhex('f4fc9fe5'):raise ValueError('unexpected '+name+' stub')
  displacement=SHIM_OFFSET-offset-8
  if displacement&3 or not -(1<<25)<=displacement<(1<<25):raise ValueError('ARM branch range')
  struct.pack_into('<I',out,offset,0xea000000|((displacement>>2)&0xffffff))
 out=legacy_sign.rehash_existing(out);after=legacy_sign.verify_legacy(out)
 if before['identifier']!=after['identifier'] or any(after['blobs'].get(k)!=v for k,v in before['blobs'].items() if k):raise ValueError('protected signing metadata changed')
 return out
