"""Plan enable_daemons for the rootfs inside a FAT32 disk image / SD drive.
 enable_in_sd.py DISK OUT.json plist...   (reads DISK only)"""
import sys,os,builtins
W=os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path[:0]=[W+r'\wifi-panel\tools',W+r'\bt-rootfs\tools']
import rootfs_patch as rp, bt_enable_daemons as m
disk,out,names=sys.argv[1],sys.argv[2],sys.argv[3:]
f,size=rp.open_target(disk,'ios6/ROOTFS.HFS',False)
MARK='<rootfs>'
class Same:
    def __init__(s): s.p=0
    def seek(s,p,w=0): s.p=p if w==0 else s.p+p; return s.p
    def read(s,n=-1):
        n=max(0,min(n if n>=0 else size,size-s.p)); f.seek(s.p); d=f.read(n); s.p+=len(d); return d
    def __enter__(s): return s
    def __exit__(s,*a): pass
ro=open
m.open=lambda p,*a,**k: Same() if p==MARK else ro(p,*a,**k)
m.hfs.open=m.open
gs=os.path.getsize
m.os.path.getsize=lambda p: size if p==MARK else gs(p)
m.main(['x',MARK,out]+names)
