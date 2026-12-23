# Usage: dyldcache_stubmap.py <cache> <image-suffix> <disassembly from dyldcache_xref.py>
# Resolves __picsymbolstub4 stubs to imported names and writes <dis>.ann. Static only.
import struct, sys, re
cache, suffix, dis = sys.argv[1], sys.argv[2], sys.argv[3]
d=open(cache,'rb').read()
moff,mcnt,ioff,icnt=struct.unpack_from('<IIII',d,16)
maps=[struct.unpack_from('<QQQII',d,moff+32*i) for i in range(mcnt)]
def a2o(a):
    for addr,size,fo,_,_ in maps:
        if addr<=a<addr+size: return fo+a-addr
for i in range(icnt):
    addr,_,_,po,_=struct.unpack_from('<QQQII',d,ioff+32*i)
    if d[po:d.index(b'\0',po)].endswith(suffix.encode()): base=addr; break
hdr=a2o(base); ncmds=struct.unpack_from('<I',d,hdr+16)[0]; off=hdr+28
stubsects=[]; symtab=dysym=None
for _ in range(ncmds):
    cmd,size=struct.unpack_from('<II',d,off)
    if cmd==1:
        nsects=struct.unpack_from('<I',d,off+48)[0]
        for k in range(nsects):
            so=off+56+68*k
            sname=d[so:so+16].split(b'\0')[0].decode(); saddr,ssize=struct.unpack_from('<II',d,so+32)
            flags,res1,res2=struct.unpack_from('<III',d,so+56)
            if flags&0xff==8: stubsects.append((sname,saddr,ssize,res1,res2))
    elif cmd==2: symtab=struct.unpack_from('<IIII',d,off+8)
    elif cmd==0xb: dysym=struct.unpack_from('<18I',d,off+8)
    off+=size
symoff,nsyms,stroff,_=symtab
indoff,nind=dysym[12],dysym[13]
stub={}
for sname,saddr,ssize,res1,res2 in stubsects:
    for j in range(ssize//res2):
        idx=struct.unpack_from('<I',d,indoff+4*(res1+j))[0]
        if idx & 0xC0000000: continue
        strx=struct.unpack_from('<I',d,symoff+12*idx)[0]
        stub[saddr+j*res2]=d[stroff+strx:d.index(b'\0',stroff+strx)].decode('latin-1')
print("stubs resolved:",len(stub),"sections",[s[0] for s in stubsects])
out=[]
for line in open(dis):
    m=re.search(r'\b(blx?|b\.w|b)\s+0x([0-9a-f]+)',line)
    if m and int(m.group(2),16) in stub:
        line=line.rstrip('\n')+'   ; -> '+stub[int(m.group(2),16)]+'\n'
    out.append(line)
open(dis+'.ann','w').writelines(out)
