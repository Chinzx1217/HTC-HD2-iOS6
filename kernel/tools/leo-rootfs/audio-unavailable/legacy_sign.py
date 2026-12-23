"""Owned ARMv7 helper signing: iOS6 SHA1 ad-hoc, never fabricate Apple CMS."""
import hashlib,struct

def commands(data):
 if len(data)<28 or struct.unpack_from('<III',data)!=(0xfeedface,12,9):raise ValueError('expected ARMv7 Mach-O')
 count,size=struct.unpack_from('<II',data,16);end=28+size
 if end>len(data) or count>256:raise ValueError('load command bounds')
 rows=[];p=28
 for _ in range(count):
  if p+8>end:raise ValueError('truncated command')
  c,n=struct.unpack_from('<II',data,p)
  if n<8 or n&3 or p+n>end:raise ValueError('invalid command')
  if c in (0x32,0x80000033,0x80000034):raise ValueError('unsupported modern dyld format')
  if c==0x21 and (n<20 or struct.unpack_from('<I',data,p+16)[0]):raise ValueError('encrypted input')
  rows.append((c,p,n));p+=n
 if p!=end:raise ValueError('command count mismatch')
 return rows

def add_command(data,command):
 rows=commands(data);end=28+struct.unpack_from('<I',data,20)[0];first=len(data)
 for c,p,n in rows:
  if c!=1:continue
  ns=struct.unpack_from('<I',data,p+48)[0]
  if 56+68*ns>n:raise ValueError('section bounds')
  for i in range(ns):
   off=struct.unpack_from('<I',data,p+56+68*i+40)[0]
   if off:first=min(first,off)
 if end+len(command)>first or any(data[end:end+len(command)]):raise ValueError('no zero header padding')
 out=bytearray(data);out[end:end+len(command)]=command;struct.pack_into('<II',out,16,len(rows)+1,struct.unpack_from('<I',data,20)[0]+len(command));return out

def signature(data):
 matches=[p for c,p,n in commands(data) if c==0x1d and n==16]
 if len(matches)!=1:raise ValueError('signature command count')
 cmd=matches[0];off,size=struct.unpack_from('<II',data,cmd+8)
 if off<28 or off+size>len(data):raise ValueError('signature bounds')
 magic,length,count=struct.unpack_from('>III',data,off)
 if magic!=0xfade0cc0 or length>size or length<12+8*count or count>16:raise ValueError('signature container')
 blobs={};positions={};ranges=[]
 for i in range(count):
  slot,pos=struct.unpack_from('>II',data,off+12+8*i)
  if slot in blobs or pos<12+8*count or pos+8>length:raise ValueError('slot bounds')
  ln=struct.unpack_from('>I',data,off+pos+4)[0]
  if ln<8 or pos+ln>length or any(pos<b and a<pos+ln for a,b in ranges):raise ValueError('blob bounds/overlap')
  ranges.append((pos,pos+ln));positions[slot]=off+pos;blobs[slot]=bytes(data[off+pos:off+pos+ln])
 if 0 not in blobs or blobs.get(65536)!=struct.pack('>II',0xfade0b01,8):raise ValueError('only honest ad-hoc empty CMS accepted')
 cd=blobs[0]
 if len(cd)<48:raise ValueError('short CodeDirectory')
 mg,ln,version,flags,ho,ident,ns,nc,limit,hs,ht,platform,ps,spare,scatter=struct.unpack_from('>9I4BII',cd)
 if mg!=0xfade0c02 or ln!=len(cd) or version!=0x20100 or flags!=2 or hs!=20 or ht!=1 or ps!=12 or scatter or limit!=off or nc!=(limit+4095)//4096 or ns>64 or ho<ns*20 or ho+nc*20>len(cd) or ident<48 or ident>=ho-ns*20:raise ValueError('not supported legacy SHA1 ad-hoc CodeDirectory')
 identifier=cd[ident:cd.index(0,ident)].decode('utf-8')
 return dict(off=off,size=size,cmd=cmd,blobs=blobs,positions=positions,version=version,flags=flags,hash_type=ht,identifier=identifier,hash_offset=ho,special=ns,pages=nc,limit=limit,cms=blobs[65536])

def verify_legacy(data):
 info=signature(data);cd=info['blobs'][0];ho=info['hash_offset']
 for i in range(info['pages']):
  if cd[ho+i*20:ho+(i+1)*20]!=hashlib.sha1(data[i*4096:min((i+1)*4096,info['limit'])]).digest():raise ValueError('code page hash mismatch')
 for slot,blob in info['blobs'].items():
  if 0<slot<=info['special'] and cd[ho-slot*20:ho-(slot-1)*20]!=hashlib.sha1(blob).digest():raise ValueError('special hash mismatch')
 return info

def rehash_existing(data):
 info=signature(data);out=bytearray(data);p=info['positions'][0]+info['hash_offset']
 for i in range(info['pages']):out[p+i*20:p+(i+1)*20]=hashlib.sha1(out[i*4096:min((i+1)*4096,info['limit'])]).digest()
 verify_legacy(out);return bytes(out)

def sign_helper(data,identifier):
 if not identifier.startswith('org.htcleo.') or '\0' in identifier:raise ValueError('owned identifier required')
 rows=commands(data)
 if any(c==0x1d for c,p,n in rows):raise ValueError('helper must be unsigned input')
 if struct.unpack_from('<I',data,12)[0]!=6:raise ValueError('helper must be MH_DYLIB')
 out=add_command(data,struct.pack('<4I',0x1d,16,0,0));off=(len(out)+15)&~15;out+=b'\0'*(off-len(out));nc=(off+4095)//4096;ident=identifier.encode()+b'\0';ho=48+len(ident);cdlen=ho+20*nc
 cd=bytearray(struct.pack('>9I4BII',0xfade0c02,cdlen,0x20100,2,ho,48,0,nc,off,20,1,0,12,0,0)+ident+b'\0'*(20*nc));length=28+len(cd)+8;size=(length+15)&~15
 for c,p,n in commands(out):
  if c==0x1d:struct.pack_into('<II',out,p+8,off,size)
  if c==1 and bytes(out[p+8:p+24]).rstrip(b'\0')==b'__LINKEDIT':
   fileoff=struct.unpack_from('<I',out,p+32)[0]
   if fileoff>off:raise ValueError('linkedit out of range')
   struct.pack_into('<I',out,p+36,off+size-fileoff);struct.pack_into('<I',out,p+28,(off+size-fileoff+4095)&~4095)
 for i in range(nc):cd[ho+i*20:ho+(i+1)*20]=hashlib.sha1(out[i*4096:min((i+1)*4096,off)]).digest()
 blob=struct.pack('>7I',0xfade0cc0,length,2,0,28,65536,28+len(cd))+cd+struct.pack('>II',0xfade0b01,8);out+=blob+b'\0'*(size-len(blob));verify_legacy(out);return bytes(out)
