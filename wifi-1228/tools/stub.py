"""stub.py FILE ADDR...  true name of a stub, from LC_DYSYMTAB's indirect table"""
import struct,sys
d=open(sys.argv[1],'rb').read(); n=struct.unpack_from('<I',d,16)[0]; o=28; S=[]
for i in range(n):
    c,z=struct.unpack_from('<II',d,o)
    if c==1:
        k=struct.unpack_from('<I',d,o+48)[0]
        for j in range(k):
            a=o+56+68*j; S.append((d[a:a+16].rstrip(b'\0').decode(),)+struct.unpack_from('<9I',d,a+32))
    if c==2: sym,ns,st,_=struct.unpack_from('<4I',d,o+8)
    if c==11: ind=struct.unpack_from('<I',d,o+56)[0]
    o+=z
for x in sys.argv[2:]:
    a=int(x,16)
    for s in S:
        ty=s[7]&255
        if s[1]<=a<s[1]+s[2]:
            print(hex(a),s[0],ty,s[8],s[9])
            if ty in(6,7,8):
                w=s[9] if ty==8 else 4
                q=s[8]+(a-s[1])//w; y=struct.unpack_from('<I',d,ind+4*q)[0]
                sx=struct.unpack_from('<I',d,sym+12*y)[0]; e=d.index(b'\0',st+sx); print('  ',d[st+sx:e].decode())