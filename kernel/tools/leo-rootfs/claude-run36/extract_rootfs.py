"""Extract IOS6/ROOTFS.HFS from a FAT32 virtual SD image (read-only)."""
import sys,struct,hashlib,importlib.util
from pathlib import Path
base=Path('/workspace/HD2')
spec=importlib.util.spec_from_file_location('fat',base/'private-reference/qemu-hd2/tools/fat_put.py');m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
v=m.Fat32(Path(sys.argv[1]))
def cl(e):return struct.unpack_from('<H',e,20)[0]<<16|struct.unpack_from('<H',e,26)[0]
_,e=v.find(v.root,b'IOS6       ');_,e=v.find(cl(e),b'ROOTFS  HFS');size=struct.unpack_from('<I',e,28)[0]
h=hashlib.sha256();rem=size
with open(sys.argv[2],'wb') as o:
    for c in v.chain(cl(e)):
        v.f.seek(v.coff(c));b=v.f.read(min(v.csize,rem));o.write(b);h.update(b);rem-=len(b)
        if not rem:break
assert rem==0;print(size,h.hexdigest())
