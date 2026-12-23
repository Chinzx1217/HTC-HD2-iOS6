import struct,hashlib
def locate(f,expected_sha=None,path='/usr/libexec/configd'):
 f.seek(1024);header=f.read(512);assert header[:2]==b'HX';block=struct.unpack_from('>I',header,40)[0];assert block==8192
 def translate(ext,pos):
  for a,n in ext:
   if pos<n*block:return a*block+pos
   pos-=n*block
  raise ValueError('fork outside inline extents')
 catalog=[struct.unpack_from('>II',header,288+i*8) for i in range(8)];catalog=[x for x in catalog if x[1]]
 def read(pos,n):
  off=translate(catalog,pos);assert translate(catalog,pos+n-1)==off+n-1;f.seek(off);return f.read(n)
 h=read(0,64);ns=struct.unpack_from('>H',h,32)[0];node=struct.unpack_from('>I',h,24)[0];assert 512<=ns<=32768;records=[];seen=set()
 while node:
  assert node not in seen and len(seen)<100000;seen.add(node);b=read(node*ns,ns);assert b[8]==255;nr=struct.unpack_from('>H',b,10)[0];assert nr<ns//4
  for i in range(nr):
   off=struct.unpack_from('>H',b,ns-2*(i+1))[0];kl=struct.unpack_from('>H',b,off)[0];parent=struct.unpack_from('>I',b,off+2)[0];nl=struct.unpack_from('>H',b,off+6)[0];assert nl<=255 and kl>=6+2*nl
   name=b[off+8:off+8+nl*2].decode('utf-16-be');p=off+((kl+3)&~1);typ=struct.unpack_from('>H',b,p)[0]
   if typ in (1,2):records.append((name,parent,typ,struct.unpack_from('>I',b,p+8)[0],b[p:p+248]))
  node=struct.unpack_from('>I',b,0)[0]
 def one(name,parent,typ):
  rows=[x for x in records if x[:3]==(name,parent,typ)];assert len(rows)==1;return rows[0]
 parts=path.strip('/').split('/');parent=2
 for part in parts[:-1]:parent=one(part,parent,1)[3]
 entry=one(parts[-1],parent,2)[4];size=struct.unpack_from('>Q',entry,88)[0];assert size<256*1024*1024
 ext=[struct.unpack_from('>II',entry,104+i*8) for i in range(8)];ext=[x for x in ext if x[1]];contents=bytearray()
 for a,n in ext:f.seek(a*block);contents+=f.read(min(n*block,size-len(contents)))
 assert len(contents)==size and (expected_sha is None or hashlib.sha256(contents).hexdigest()==expected_sha)
 return bytes(contents),lambda p:translate(ext,p)
