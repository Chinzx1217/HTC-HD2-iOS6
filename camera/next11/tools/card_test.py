r"""card_test.py camera   the card script on release-pack\ref\ROOTFS.HFS, which is only read; all writes stay in memory.
first write, again (= already installed), the phone runs (settings change), --old, --old again, write again."""
import ctypes,hashlib,io,os,plistlib,sys,runpy
ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1),0x40)
sys.dont_write_bytecode=True
W = os.environ['HD2_WORK']
REF=W+r'\release-pack\ref\ROOTFS.HFS'
sys.path[:0]=[W+r'\cell\calls\ios',W+r'\music']
import steps as s, rootfs_patch as rp
B=4096;mem={}
class V:
    def __init__(self,w):self.f=open(REF,'rb');self.w=w;self.pos=0;self.size=os.path.getsize(REF)
    def seek(self,o,h=0):self.pos=o if h==0 else self.pos+o if h==1 else self.size+o;return self.pos
    def tell(self):return self.pos
    def read(self,n=-1):
        n=self.size-self.pos if n<0 else max(0,min(n,self.size-self.pos))
        self.f.seek(self.pos);d=bytearray(self.f.read(n));a=self.pos
        for k in range(a//B,(a+n+B-1)//B):
            if k in mem:
                x=max(a,k*B);y=min(a+n,k*B+B);d[x-a:y-a]=mem[k][x-k*B:y-k*B]
        self.pos+=n;return bytes(d)
    def write(self,b):
        assert self.w;p=self.pos;i=0
        while i<len(b):
            k,o=divmod(p+i,B)
            if k not in mem:self.f.seek(k*B);mem[k]=bytearray(self.f.read(B))
            n=min(B-o,len(b)-i);mem[k][o:o+n]=b[i:i+n];i+=n
        self.pos+=len(b);return len(b)
    def flush(self):pass
    def fileno(self):return -1
    def close(self):self.f.close()
    def __enter__(self):return self
    def __exit__(self,*a):self.close()
os.fsync=lambda n:None
rp.open_target=lambda image,inner,w:(V(w),os.path.getsize(REF))
which=sys.argv[1]
script={'needle':W+r'\compass\smooth\card_needle.py','camera':W+r'\camera\next11\tools\card_camera.py'}[which]
files={'needle':['/usr/lib/leo-back.dylib','/private/var/mobile/Library/Preferences/com.apple.locationd.plist'],'camera':['/usr/lib/leo-camera.dylib']}[which]
def look(p):
    f=V(False);c=s.Grow(f);b=c.v.read_file(p);return b
def show(t):
    print('   >>',t,[hashlib.sha256(look(p)).hexdigest()[:8].upper() if not p.endswith('plist') else plistlib.loads(look(p)) for p in files])
def go(*w):
    print('---',' '.join(w));sys.argv=[script,REF,*w]
    try:runpy.run_path(script,run_name='__main__')
    except SystemExit as x:print('   EXIT',x)
def phone():
    p='/private/var/mobile/Library/Preferences/com.apple.locationd.plist'
    f=V(True);c=s.Grow(f);d=plistlib.loads(c.v.read_file(p));d['WrittenByThePhone']=1234
    c.put(p,plistlib.dumps(d,fmt=plistlib.FMT_BINARY));c.finish();s.check(c,c.plan());c.commit(f)
if len(sys.argv)>2:    # the library that is on the card now, e.g. camera\next\out\leo-camera.dylib
    f=V(True);c=s.Grow(f);c.put(files[0],open(sys.argv[2],'rb').read());c.finish();c.commit(f)
show('before');go('--write');show('after');go('--write');phone();show('phone ran')
go('--old','--write');show('old');go('--old');go('--write');show('new again')
if which=='needle':go('--last','--write');show('last');go('--write')
# an unknown file must be refused
f=V(True);c=s.Grow(f);c.put(files[0],b'x'*5000);c.finish();c.commit(f)
go('--write');go('--old','--write')
