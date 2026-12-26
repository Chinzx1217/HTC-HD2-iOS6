import sys,os
sys.dont_write_bytecode=True
A=os.path.dirname(os.path.abspath(__file__)); W=os.path.dirname(A)
sys.path[:0]=[W+r'\hd2-settings\next\tools',W+r'\music']
from grow import Grow
from hfs_add import rp
f,_=rp.open_target(W+r'\release-pack\ref\ROOTFS.HFS',None,False); c=Grow(f)
for p in sys.argv[1:]:
    print('==',p)
    try: print('  '.join('%s'%(e['name']) for e in c.v.listdir(p)))
    except Exception as x: print(repr(x))
